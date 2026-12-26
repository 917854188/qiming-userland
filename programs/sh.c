/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * qiming-sh: a small shell for QimingOS.
 *
 *   sh                 interactive prompts with "$ ", executes lines
 *   sh -c COMMAND      execute one command line and exit with its status
 *
 * Syntax: words separated by whitespace; '...' and "..." quoting; backslash
 * escapes; several commands per line separated by ';'; a trailing '&' starts
 * a command in the background; pipelines with '|' (up to 4 stages);
 * redirections '<' (stdin), '>' (stdout, truncate) and '>>' (stdout, append);
 * trailing "#" starts a comment.  Builtins: cd [dir], pwd, echo [-n] words,
 * jobs, fg [%id], bg [%id], exit [code], help.  Anything else is execve()d -
 * by path if it contains '/', otherwise from /bin.  A command that is not
 * found makes the shell status 127; a non-zero exit from any pipeline stage
 * is reported as the status of the last stage.
 *
 * Job control: the shell keeps a table of background and stopped jobs.
 * A foreground command that is stopped (SIGTSTP from Ctrl-Z, or SIGSTOP)
 * becomes a job; `jobs` lists jobs as Running/Stopped/Done, `bg %N` resumes
 * a stopped job in the background and `fg %N` resumes it and waits for it in
 * the foreground.  The shell itself ignores SIGINT and SIGTSTP so Ctrl-C and
 * Ctrl-Z only affect the foreground program.
 */
#include <qk.h>
#include <qiming/syscall.h>

#define LINE_MAX   256
#define ARG_MAX    24
#define PATH_BUF   160
#define MAX_STAGES 4
#define JOB_MAX    8
#define JOB_PIDS   4
#define CMD_MAX    72

struct stage {
    int argc;
    char *argv[ARG_MAX + 1];
    char *in_path;
    char *out_path;
    int out_append;
};

struct job {
    int used;
    int id;
    int npids;
    long pids[JOB_PIDS]; /* 0 marks a child that has been reaped */
    int state;           /* 0 running, 1 stopped, 2 done */
    int status;
    char cmd[CMD_MAX];
};

static int last_status;
static char store[LINE_MAX * 2];
static size_t store_used;
static struct job jobs[JOB_MAX];
static int next_job = 1;

static int copy_path(char *out, unsigned long cap, const char *a, const char *b)
{
    unsigned long al = strlen(a);
    unsigned long bl = strlen(b);

    if (al + bl + 1 > cap)
        return -1;
    memcpy(out, a, al);
    memcpy(out + al, b, bl + 1);
    return 0;
}

static int build_cmd_path(const char *name, char *path, unsigned long cap)
{
    if (strchr(name, '/')) {
        if (strlen(name) + 1 > cap)
            return -1;
        strcpy(path, name);
        return 0;
    }
    return copy_path(path, cap, "/bin/", name);
}

/* Write a whole string to a descriptor, returning 0 or the negative error. */
static int put_str_fd(int fd, const char *s)
{
    size_t len = strlen(s);
    size_t off = 0;

    while (off < len) {
        long w = qk_write(fd, s + off, len - off);

        if (w < 0)
            return (int)w;
        if (w == 0)
            return -QK_EIO;
        off += (size_t)w;
    }
    return 0;
}

static int status_code(int st)
{
    if (QK_WIFSTOPPED(st))
        return 128 + QK_WSTOPSIG(st);
    if (QK_WIFSIGNALED(st))
        return 128 + QK_WTERMSIG(st);
    return QK_WEXITSTATUS(st);
}

static void copy_cmd(char *dst, size_t cap, const char *src, size_t len)
{
    if (len >= cap)
        len = cap - 1;
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t'))
        len--;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

/* Join the stages' words with spaces, e.g. "sleep 5 | cat". */
static void stages_text(struct stage *stages, int n, char *out, size_t cap)
{
    size_t used = 0;

    if (cap == 0)
        return;
    out[0] = '\0';
    for (int i = 0; i < n; i++) {
        if (i > 0 && used + 3 < cap) {
            out[used++] = ' ';
            out[used++] = '|';
            out[used++] = ' ';
        }
        for (int a = 0; a < stages[i].argc; a++) {
            const char *w = stages[i].argv[a];
            size_t wl = strlen(w);

            if (a > 0 && used + 1 < cap)
                out[used++] = ' ';
            if (used + wl >= cap)
                wl = cap - 1 - used;
            memcpy(out + used, w, wl);
            used += wl;
        }
    }
    out[used] = '\0';
}

static struct job *job_alloc(void)
{
    for (int i = 0; i < JOB_MAX; i++) {
        if (!jobs[i].used)
            return &jobs[i];
    }
    /* Reuse a done job nobody has looked at yet. */
    for (int i = 0; i < JOB_MAX; i++) {
        if (jobs[i].state == 2) {
            jobs[i].used = 0;
            return &jobs[i];
        }
    }
    return 0;
}

static struct job *job_find(const char *arg)
{
    if (!arg || !*arg) {
        struct job *best = 0;

        for (int i = 0; i < JOB_MAX; i++) {
            if (jobs[i].used && (!best || jobs[i].id > best->id))
                best = &jobs[i];
        }
        return best;
    }
    const char *s = arg;

    if (*s == '%')
        s++;
    int id = (int)qk_atoi(s);

    if (id <= 0)
        return 0;
    for (int i = 0; i < JOB_MAX; i++) {
        if (jobs[i].used && jobs[i].id == id)
            return &jobs[i];
    }
    return 0;
}

/* Reap finished background jobs without blocking. */
static void jobs_reap(void)
{
    for (int j = 0; j < JOB_MAX; j++) {
        struct job *jb = &jobs[j];

        if (!jb->used || jb->state == 2)
            continue;
        int still = 0;
        int last_st = jb->status;

        for (int i = 0; i < jb->npids; i++) {
            if (jb->pids[i] == 0)
                continue;
            int st = 0;
            int options = QK_WNOHANG | (jb->state == 1 ? QK_WUNTRACED : 0);
            long w = qk_wait4(jb->pids[i], &st, options);

            if (w == 0) {
                still = 1;
                continue;
            }
            if (w > 0) {
                if (QK_WIFSTOPPED(st)) {
                    still = 1;
                } else {
                    last_st = st;
                    jb->pids[i] = 0;
                }
            } else {
                jb->pids[i] = 0;
            }
        }
        if (!still) {
            jb->state = 2;
            jb->status = last_st;
        }
    }
}

/* Wait for the stopped background job `jb` in the foreground: resume it and
 * wait for every child.  Returns the job's exit status or 128 + signal. */
static int job_fg_wait(struct job *jb)
{
    int last = 1;

    for (int i = 0; i < jb->npids; i++) {
        if (jb->pids[i] == 0)
            continue;
        int st = 0;
        long w = qk_wait4(jb->pids[i], &st, QK_WUNTRACED);

        if (w < 0) {
            jb->pids[i] = 0;
            continue;
        }
        if (QK_WIFSTOPPED(st)) {
            jb->state = 1;
            qk_printf("[%d] Stopped %s\n", jb->id, jb->cmd);
            return 128 + QK_WSTOPSIG(st);
        }
        jb->pids[i] = 0;
        if (QK_WIFSIGNALED(st)) {
            qk_eputs("sh: killed by signal ");
            qk_printf("%d\n", QK_WTERMSIG(st));
        }
        last = status_code(st);
    }
    jb->used = 0;
    return last;
}

static int run_builtin(int argc, char *const argv[], int *handled)
{
    *handled = 1;
    if (strcmp(argv[0], "exit") == 0) {
        int code = (argc > 1) ? (int)qk_atoi(argv[1]) : last_status;
        qk_exit(code);
    }
    if (strcmp(argv[0], "cd") == 0) {
        const char *dir = (argc > 1) ? argv[1] : "/";
        int r = qk_chdir(dir);

        if (r < 0) {
            qk_eputs("sh: cd: ");
            qk_eputs(dir);
            qk_eputs(": ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            return 1;
        }
        return 0;
    }
    if (strcmp(argv[0], "pwd") == 0) {
        char buf[PATH_BUF];
        long r = qk_getcwd(buf, sizeof buf);

        if (r < 0) {
            qk_eputs("sh: pwd: ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            return 1;
        }
        qk_puts(buf);
        qk_puts("\n");
        return 0;
    }
    if (strcmp(argv[0], "echo") == 0) {
        int newline = 1;
        int start = 1;
        int err = 0;

        if (argc > 1 && strcmp(argv[1], "-n") == 0) {
            newline = 0;
            start = 2;
        }
        for (int i = start; i < argc && err == 0; i++) {
            if (i > start)
                err = put_str_fd(1, " ");
            if (err == 0)
                err = put_str_fd(1, argv[i]);
        }
        if (newline && err == 0)
            err = put_str_fd(1, "\n");
        if (err != 0) {
            qk_eputs("sh: echo: ");
            qk_eputs(qk_strerror(err));
            qk_eputs("\n");
            return 1;
        }
        return 0;
    }
    if (strcmp(argv[0], "jobs") == 0) {
        jobs_reap();
        for (int i = 0; i < JOB_MAX; i++) {
            struct job *jb = &jobs[i];

            if (!jb->used)
                continue;
            const char *name = "Running";

            if (jb->state == 1)
                name = "Stopped";
            else if (jb->state == 2)
                name = "Done";
            qk_printf("[%d] %s %s\n", jb->id, name, jb->cmd);
            if (jb->state == 2)
                jb->used = 0;
        }
        return 0;
    }
    if (strcmp(argv[0], "fg") == 0 || strcmp(argv[0], "bg") == 0) {
        int is_fg = (argv[0][0] == 'f');
        struct job *jb = job_find(argc > 1 ? argv[1] : 0);

        if (!jb) {
            qk_eputs("sh: ");
            qk_eputs(argv[0]);
            qk_eputs(": no such job\n");
            return 1;
        }
        for (int i = 0; i < jb->npids; i++) {
            if (jb->pids[i] != 0)
                qk_kill(jb->pids[i], QK_SIGCONT);
        }
        jb->state = 0;
        if (!is_fg) {
            qk_printf("[%d] %s &\n", jb->id, jb->cmd);
            return 0;
        }
        qk_printf("[%d] %s\n", jb->id, jb->cmd);
        return job_fg_wait(jb);
    }
    if (strcmp(argv[0], "help") == 0) {
        qk_puts("qiming-sh builtins: cd [dir] pwd echo [-n] exit [code] jobs "
                "fg [%job] bg [%job] help\n");
        qk_puts("other commands run from /bin or by path; ';' separates commands,"
                " '&' backgrounds, '|' makes a pipeline, '<' '>' '>>' redirect\n");
        return 0;
    }
    *handled = 0;
    return 0;
}

static void exec_fail(const char *name, long err)
{
    qk_eputs("sh: ");
    qk_eputs(name);
    qk_eputs(": ");
    if (err == -QK_ENOENT)
        qk_eputs("not found\n");
    else {
        qk_eputs(qk_strerror(err));
        qk_eputs("\n");
    }
}

/* Run one command inside a freshly forked child; never returns. */
static int child_exec(const struct stage *st)
{
    int handled = 0;
    int bst = run_builtin(st->argc, st->argv, &handled);

    if (handled)
        return bst;

    char path[PATH_BUF];
    if (build_cmd_path(st->argv[0], path, sizeof path) != 0) {
        qk_eputs("sh: command name too long\n");
        return 127;
    }
    char *envp[1] = { 0 };
    long err = qk_execve(path, st->argv, envp);

    exec_fail(st->argv[0], err);
    return err == -QK_ENOENT ? 127 : 126;
}

/* Turn a stopped foreground child (or pipeline) into a job entry. */
static void job_record_stopped(long *pids, int n, const char *cmd)
{
    struct job *jb = job_alloc();

    if (!jb) {
        qk_eputs("sh: too many jobs\n");
        for (int i = 0; i < n; i++)
            qk_kill(pids[i], QK_SIGKILL);
        return;
    }
    jb->used = 1;
    jb->id = next_job++;
    jb->npids = 0;
    for (int i = 0; i < n && jb->npids < JOB_PIDS; i++)
        jb->pids[jb->npids++] = pids[i];
    jb->state = 1;
    jb->status = 0;
    copy_cmd(jb->cmd, sizeof jb->cmd, cmd, strlen(cmd));
    qk_printf("[%d] Stopped %s\n", jb->id, jb->cmd);
}

/* One command without pipes or redirections: builtins run in the shell
 * process (so cd/exit affect the shell), external programs in a child. */
static int run_simple(const struct stage *st)
{
    int handled = 0;
    int bst = run_builtin(st->argc, st->argv, &handled);

    if (handled)
        return bst;

    long pid = qk_fork();
    if (pid < 0) {
        qk_eputs("sh: fork: ");
        qk_eputs(qk_strerror(pid));
        qk_eputs("\n");
        return 1;
    }
    if (pid == 0) {
        int code = child_exec(st);
        qk_exit(code);
        for (;;)
            ;
    }

    int status = 0;
    long w = qk_wait4(pid, &status, QK_WUNTRACED);

    if (w < 0) {
        qk_eputs("sh: wait4: ");
        qk_eputs(qk_strerror(w));
        qk_eputs("\n");
        return 1;
    }
    if (QK_WIFSTOPPED(status)) {
        long pids[1] = { pid };
        char cmd[CMD_MAX];

        copy_cmd(cmd, sizeof cmd, st->argv[0], strlen(st->argv[0]));
        job_record_stopped(pids, 1, cmd);
        return 128 + QK_WSTOPSIG(status);
    }
    if (QK_WIFSIGNALED(status)) {
        int sig = QK_WTERMSIG(status);

        qk_eputs("sh: ");
        qk_eputs(st->argv[0]);
        qk_puts(": killed by signal ");
        qk_printf("%d\n", sig);
        return 128 + sig;
    }
    return QK_WEXITSTATUS(status);
}

/* Fork every stage of a pipeline.  Returns 0 on success (pids[] filled with
 * the started children) or -1. */
static int spawn_pipeline(struct stage *stages, int n, long *pids)
{
    int pfd[MAX_STAGES][2];

    for (int i = 0; i < n - 1; i++) {
        int pr = qk_pipe(pfd[i]);

        if (pr < 0) {
            qk_eputs("sh: pipe: ");
            qk_eputs(qk_strerror(pr));
            qk_eputs("\n");
            for (int k = 0; k < i; k++) {
                qk_close(pfd[k][0]);
                qk_close(pfd[k][1]);
            }
            return -1;
        }
    }

    int started = 0;

    for (int i = 0; i < n; i++) {
        long pid = qk_fork();

        if (pid < 0) {
            qk_eputs("sh: fork: ");
            qk_eputs(qk_strerror(pid));
            qk_eputs("\n");
            for (int k = 0; k < n - 1; k++) {
                qk_close(pfd[k][0]);
                qk_close(pfd[k][1]);
            }
            for (int k = 0; k < started; k++) {
                int wst = 0;
                qk_wait4(pids[k], &wst, 0);
            }
            return -1;
        }
        if (pid == 0) {
            if (i > 0)
                qk_dup2(pfd[i - 1][0], 0);
            if (i < n - 1)
                qk_dup2(pfd[i][1], 1);
            if (stages[i].in_path) {
                int fd = qk_open(stages[i].in_path, QK_O_RDONLY);

                if (fd < 0) {
                    qk_eputs("sh: ");
                    qk_eputs(stages[i].in_path);
                    qk_eputs(": ");
                    qk_eputs(qk_strerror(fd));
                    qk_eputs("\n");
                    qk_exit(1);
                }
                qk_dup2(fd, 0);
                qk_close(fd);
            }
            if (stages[i].out_path) {
                int fl = QK_O_WRONLY | QK_O_CREAT |
                         (stages[i].out_append ? QK_O_APPEND : QK_O_TRUNC);
                int fd = qk_open(stages[i].out_path, fl);

                if (fd < 0) {
                    qk_eputs("sh: ");
                    qk_eputs(stages[i].out_path);
                    qk_eputs(": ");
                    qk_eputs(qk_strerror(fd));
                    qk_eputs("\n");
                    qk_exit(1);
                }
                qk_dup2(fd, 1);
                qk_close(fd);
            }
            for (int k = 0; k < n - 1; k++) {
                qk_close(pfd[k][0]);
                qk_close(pfd[k][1]);
            }
            int code = child_exec(&stages[i]);
            qk_exit(code);
            for (;;)
                ;
        }
        pids[started++] = pid;
    }

    for (int k = 0; k < n - 1; k++) {
        qk_close(pfd[k][0]);
        qk_close(pfd[k][1]);
    }
    return 0;
}

static int run_pipeline(struct stage *stages, int n, int background)
{
    char cmd[CMD_MAX];

    stages_text(stages, n, cmd, sizeof cmd);
    if (n == 1 && !stages[0].in_path && !stages[0].out_path && !background)
        return run_simple(&stages[0]);

    long pids[MAX_STAGES];
    int started = 0;

    if (spawn_pipeline(stages, n, pids) < 0)
        return 1;
    started = n;

    if (background) {
        struct job *jb = job_alloc();

        if (!jb) {
            qk_eputs("sh: too many jobs\n");
            for (int i = 0; i < started; i++)
                qk_kill(pids[i], QK_SIGKILL);
            return 1;
        }
        jb->used = 1;
        jb->id = next_job++;
        jb->npids = 0;
        for (int i = 0; i < started && jb->npids < JOB_PIDS; i++)
            jb->pids[jb->npids++] = pids[i];
        jb->state = 0;
        jb->status = 0;
        copy_cmd(jb->cmd, sizeof jb->cmd, cmd, strlen(cmd));
        qk_printf("[%d] %ld\n", jb->id, pids[0]);
        return 0;
    }

    int last = 1;

    for (int i = 0; i < started; i++) {
        int status = 0;
        long w = qk_wait4(pids[i], &status, QK_WUNTRACED);

        if (w >= 0 && QK_WIFSTOPPED(status)) {
            /* The first stopped stage freezes the whole job; record the
             * stopped child and the not-yet-reaped stages behind it. */
            job_record_stopped(pids + i, started - i, cmd);
            return 128 + QK_WSTOPSIG(status);
        }
        int code;

        if (w < 0) {
            code = 1;
        } else if (QK_WIFSIGNALED(status)) {
            int sig = QK_WTERMSIG(status);

            if (i == started - 1) {
                qk_eputs("sh: killed by signal ");
                qk_printf("%d\n", sig);
            }
            code = 128 + sig;
        } else {
            code = QK_WEXITSTATUS(status);
        }
        if (i == started - 1)
            last = code;
    }
    return last;
}

/* Read one word from *pp; returns 1 on success, 0 at the end of a stage
 * (a delimiter was reached) or -1 on a syntax error. */
static int read_word(char **pp, char **out)
{
    char *p = *pp;

    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == '\0' || *p == ';' || *p == '|' || *p == '#' || *p == '<' ||
        *p == '>' || *p == '&')
        return 0;

    char *start = &store[store_used];
    char quote = 0;

    while (*p) {
        char c = *p;

        if (quote) {
            if (c == quote) {
                quote = 0;
                p++;
                continue;
            }
            if (c == '\\' && quote == '"' && p[1]) {
                p++;
                c = *p;
            }
        } else {
            if (c == ' ' || c == '\t' || c == ';' || c == '|' || c == '#' ||
                c == '<' || c == '>' || c == '&')
                break;
            if (c == '"' || c == '\'') {
                quote = c;
                p++;
                continue;
            }
            if (c == '\\' && p[1]) {
                p++;
                c = *p;
            }
        }
        if (store_used + 1 >= sizeof store) {
            qk_eputs("sh: command line too long\n");
            return -1;
        }
        store[store_used++] = c;
        p++;
    }
    if (quote) {
        qk_eputs("sh: syntax error: unterminated quote\n");
        return -1;
    }
    if (store_used + 1 >= sizeof store) {
        qk_eputs("sh: command line too long\n");
        return -1;
    }
    store[store_used++] = '\0';
    *out = start;
    *pp = p;
    return 1;
}

/* Parse one pipeline stage: words plus optional redirections, stopping at
 * '|', ';', '&', '#', end of line or the next redirection.  Returns 0 or -1. */
static int parse_stage(char **pp, struct stage *st)
{
    memset(st, 0, sizeof *st);

    for (;;) {
        char *p = *pp;

        while (*p == ' ' || *p == '\t')
            p++;
        *pp = p;
        if (*p == '\0' || *p == ';' || *p == '|' || *p == '#' || *p == '&')
            return 0;

        if (*p == '<' || *p == '>') {
            int kind = (*p == '<') ? 1 : 2;

            if (kind == 2 && p[1] == '>') {
                kind = 3;
                p++;
            }
            p++;
            *pp = p;
            char *target = 0;
            int r = read_word(pp, &target);

            if (r != 1) {
                qk_eputs("sh: syntax error: missing redirection target\n");
                return -1;
            }
            if (kind == 1) {
                st->in_path = target;
            } else {
                st->out_path = target;
                st->out_append = (kind == 3);
            }
            continue;
        }

        if (st->argc >= ARG_MAX) {
            qk_eputs("sh: too many arguments\n");
            return -1;
        }
        char *w = 0;
        int r = read_word(pp, &w);

        if (r < 0)
            return -1;
        if (r == 0)
            return 0;
        st->argv[st->argc++] = w;
    }
}

/* Execute a line that may hold several ';'-separated pipelines (a trailing
 * '&' backgrounds the command).  The line is scanned but never modified;
 * token text is stored in the static store. */
static int exec_line(char *p)
{
    static struct stage stages[MAX_STAGES];

    jobs_reap();
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == ';' || *p == '&')
            p++;
        if (*p == '\0' || *p == '#')
            break;

        store_used = 0;
        int n = 0;
        int syntax = 0;

        for (;;) {
            if (n >= MAX_STAGES) {
                qk_eputs("sh: too many pipeline stages\n");
                syntax = 1;
                break;
            }
            int r = parse_stage(&p, &stages[n]);

            if (r < 0) {
                syntax = 1;
                break;
            }
            if (stages[n].argc == 0) {
                if (*p == '|' || n > 0) {
                    qk_eputs("sh: syntax error: missing command\n");
                    syntax = 1;
                }
                break;
            }
            stages[n].argv[stages[n].argc] = 0;
            n++;
            while (*p == ' ' || *p == '\t')
                p++;
            if (*p == '|') {
                p++;
                continue;
            }
            break;
        }
        while (*p == ' ' || *p == '\t')
            p++;
        int background = (*p == '&');

        if (syntax) {
            last_status = 2;
        } else if (n > 0) {
            last_status = run_pipeline(stages, n, background);
        }

        while (*p && *p != ';' && *p != '&' && *p != '#')
            p++;
        if (*p == '#')
            break;
        if (*p == ';' || *p == '&') {
            p++;
            continue;
        }
        break;
    }
    return last_status;
}

/* Buffered stdin: the kernel returns a whole line per read(), so reading in
 * chunks keeps multi-character input from being consumed faster than one
 * read(2) of length 1 would allow. */
static char inbuf[LINE_MAX];
static size_t inpos;
static size_t inlen;

static int sh_getchar(void)
{
    if (inpos >= inlen) {
        long n = qk_read(0, inbuf, sizeof inbuf);

        if (n == -QK_EINTR) {
            inpos = inlen = 0;
            return -2; /* Ctrl-C / Ctrl-Z: discard the partial line */
        }
        if (n <= 0)
            return -1;
        inpos = 0;
        inlen = (size_t)n;
    }
    return (unsigned char)inbuf[inpos++];
}

static void sh_ignore_signals(void)
{
    struct qk_sigaction sa;

    sa.sa_handler = QK_SIG_IGN;
    sa.sa_flags = 0;
    sa.sa_restorer = 0;
    qk_sigaction(QK_SIGINT, &sa, 0);
    qk_sigaction(QK_SIGTSTP, &sa, 0);
}

int main(int argc, char **argv)
{
    last_status = 0;
    sh_ignore_signals();
    if (argc >= 3 && strcmp(argv[1], "-c") == 0)
        return exec_line(argv[2]);
    if (argc >= 2) {
        qk_eputs("sh: usage: sh [-c command]\n");
        return 2;
    }

    for (;;) {
        char line[LINE_MAX];
        size_t len = 0;
        int eof = 0;

        jobs_reap();
        qk_puts("$ ");
        while (len + 1 < sizeof line) {
            int c = sh_getchar();

            if (c == -2) {
                len = 0;
                qk_puts("$ ");
                continue;
            }
            if (c < 0) {
                eof = 1;
                break;
            }
            if (c == '\n')
                break;
            line[len++] = (char)c;
        }
        line[len] = '\0';
        if (eof && len == 0)
            break;
        last_status = exec_line(line);
        if (eof)
            break;
    }
    return last_status;
}
