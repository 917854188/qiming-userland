/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * qiming-sh: a small shell for QimingOS.
 *
 *   sh                 interactive prompts with "$ ", executes lines
 *   sh -c COMMAND      execute one command line and exit with its status
 *
 * Syntax: words separated by whitespace; '...' and "..." quoting; backslash
 * escapes; several commands per line separated by ';'; pipelines with '|'
 * (up to 4 stages); redirections '<' (stdin), '>' (stdout, truncate) and '>>'
 * (stdout, append); trailing "#" starts a comment.  Builtins: cd [dir], pwd,
 * echo [-n] words, exit [code], help.  Anything else is execve()d - by path
 * if it contains '/', otherwise from /bin.  A command that is not found makes
 * the shell status 127; a non-zero exit from any pipeline stage is reported
 * as the status of the last stage.
 */
#include <qk.h>
#include <qiming/syscall.h>

#define LINE_MAX   256
#define ARG_MAX    24
#define PATH_BUF   160
#define MAX_STAGES 4

struct stage {
    int argc;
    char *argv[ARG_MAX + 1];
    char *in_path;
    char *out_path;
    int out_append;
};

static int last_status;
static char store[LINE_MAX * 2];
static size_t store_used;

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
    if (strcmp(argv[0], "help") == 0) {
        qk_puts("qiming-sh builtins: cd [dir] pwd echo [-n] exit [code] help\n");
        qk_puts("other commands run from /bin or by path; ';' separates commands,"
                " '|' makes a pipeline, '<' '>' '>>' redirect\n");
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
    long w = qk_wait4(pid, &status, 0);

    if (w < 0) {
        qk_eputs("sh: wait4: ");
        qk_eputs(qk_strerror(w));
        qk_eputs("\n");
        return 1;
    }
    if (status & 0x7f) {
        int sig = status & 0x7f;

        qk_eputs("sh: ");
        qk_eputs(st->argv[0]);
        qk_puts(": killed by signal ");
        qk_printf("%d\n", sig);
        return 128 + sig;
    }
    return (status >> 8) & 0xff;
}

static int run_pipeline(struct stage *stages, int n)
{
    if (n == 1 && !stages[0].in_path && !stages[0].out_path)
        return run_simple(&stages[0]);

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
            return 1;
        }
    }

    long pids[MAX_STAGES];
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
            return 1;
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

    int last = 1;

    for (int i = 0; i < started; i++) {
        int status = 0;
        long w = qk_wait4(pids[i], &status, 0);
        int code;

        if (w < 0) {
            code = 1;
        } else if (status & 0x7f) {
            int sig = status & 0x7f;
            if (i == started - 1) {
                qk_eputs("sh: killed by signal ");
                qk_printf("%d\n", sig);
            }
            code = 128 + sig;
        } else {
            code = (status >> 8) & 0xff;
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
    if (*p == '\0' || *p == ';' || *p == '|' || *p == '#' || *p == '<' || *p == '>')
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
                c == '<' || c == '>')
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
 * '|', ';', '#', end of line or the next redirection.  Returns 0 or -1. */
static int parse_stage(char **pp, struct stage *st)
{
    memset(st, 0, sizeof *st);

    for (;;) {
        char *p = *pp;

        while (*p == ' ' || *p == '\t')
            p++;
        *pp = p;
        if (*p == '\0' || *p == ';' || *p == '|' || *p == '#')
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

/* Execute a line that may hold several ';'-separated pipelines.  The line is
 * scanned but never modified; token text is stored in the static store. */
static int exec_line(char *p)
{
    static struct stage stages[MAX_STAGES];

    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == ';')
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

        if (syntax) {
            last_status = 2;
        } else if (n > 0) {
            last_status = run_pipeline(stages, n);
        }

        while (*p && *p != ';' && *p != '#')
            p++;
        if (*p == '#')
            break;
        if (*p == ';') {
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
            return -2; /* Ctrl-C: discard the partial line */
        }
        if (n <= 0)
            return -1;
        inpos = 0;
        inlen = (size_t)n;
    }
    return (unsigned char)inbuf[inpos++];
}

static void sh_ignore_sigint(void)
{
    struct qk_sigaction sa;
    sa.sa_handler = QK_SIG_IGN;
    sa.sa_flags = 0;
    sa.sa_restorer = 0;
    qk_sigaction(QK_SIGINT, &sa, 0);
}

int main(int argc, char **argv)
{
    last_status = 0;
    sh_ignore_sigint();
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
