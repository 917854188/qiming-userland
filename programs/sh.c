/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * qiming-sh: a small shell for QimingOS.
 *
 *   sh                 interactive prompts with "$ ", executes lines
 *   sh -c COMMAND      execute one command line and exit with its status
 *
 * Syntax: words separated by whitespace; '...' and "..." quoting; backslash
 * escapes; several commands per line separated by ';'; trailing "#" starts
 * a comment.  Builtins: cd [dir], pwd, echo [-n] words, exit [code], help.
 * Anything else is execve()d - by path if it contains '/', otherwise from
 * /bin.  A command that is not found makes the shell status 127.
 */
#include <qk.h>

#define LINE_MAX 256
#define ARG_MAX 24
#define PATH_BUF 160

static int last_status;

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

static int run_builtin(int argc, char **argv, int *handled)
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

        if (argc > 1 && strcmp(argv[1], "-n") == 0) {
            newline = 0;
            start = 2;
        }
        for (int i = start; i < argc; i++) {
            if (i > start)
                qk_puts(" ");
            qk_puts(argv[i]);
        }
        if (newline)
            qk_puts("\n");
        return 0;
    }
    if (strcmp(argv[0], "help") == 0) {
        qk_puts("qiming-sh builtins: cd [dir] pwd echo [-n] exit [code] help\n");
        qk_puts("other commands run from /bin or by path; use ';' between commands\n");
        return 0;
    }
    *handled = 0;
    return 0;
}

static int run_command(int argc, char **argv)
{
    int handled = 0;
    int st = run_builtin(argc, argv, &handled);

    if (handled)
        return st;

    char path[PATH_BUF];
    if (strchr(argv[0], '/')) {
        if (strlen(argv[0]) + 1 > sizeof path) {
            qk_eputs("sh: command path too long\n");
            return 127;
        }
        strcpy(path, argv[0]);
    } else if (copy_path(path, sizeof path, "/bin/", argv[0]) != 0) {
        qk_eputs("sh: command name too long\n");
        return 127;
    }

    long pid = qk_fork();
    if (pid < 0) {
        qk_eputs("sh: fork: ");
        qk_eputs(qk_strerror(pid));
        qk_eputs("\n");
        return 1;
    }
    if (pid == 0) {
        char *envp[1] = { 0 };
        long err = qk_execve(path, argv, envp);

        qk_eputs("sh: ");
        qk_eputs(argv[0]);
        qk_eputs(": ");
        if (err == -QK_ENOENT) {
            qk_eputs("not found\n");
            qk_exit(127);
        }
        qk_eputs(qk_strerror(err));
        qk_eputs("\n");
        qk_exit(126);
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
        qk_eputs(argv[0]);
        qk_puts(": killed by signal ");
        qk_printf("%d\n", sig);
        return 128 + sig;
    }
    return (status >> 8) & 0xff;
}

/* Execute a line that may hold several ';'-separated commands.  The line is
 * scanned but never modified; token text is stored in a static buffer. */
static int exec_line(char *p)
{
    static char store[LINE_MAX];

    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == ';')
            p++;
        if (*p == '\0' || *p == '#')
            break;

        char *argv[ARG_MAX + 1];
        int argc = 0;
        size_t used = 0;
        int syntax = 0;

        for (;;) {
            while (*p == ' ' || *p == '\t')
                p++;
            if (*p == '\0' || *p == ';' || *p == '#')
                break;
            if (argc >= ARG_MAX) {
                qk_eputs("sh: too many arguments\n");
                syntax = 1;
                break;
            }
            argv[argc++] = &store[used];
            char quote = 0;
            while (*p &&
                   (quote || (*p != ' ' && *p != '\t' && *p != ';' && *p != '#'))) {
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
                if (used + 1 >= sizeof store) {
                    qk_eputs("sh: command line too long\n");
                    syntax = 1;
                    break;
                }
                store[used++] = c;
                p++;
            }
            if (syntax)
                break;
            if (quote) {
                qk_eputs("sh: syntax error: unterminated quote\n");
                syntax = 1;
                break;
            }
            store[used++] = '\0';
        }

        if (syntax) {
            last_status = 2;
        } else if (argc > 0) {
            argv[argc] = 0; /* execve() needs a NULL-terminated argv */
            last_status = run_command(argc, argv);
        }
        while (*p && *p != ';')
            p++;
        if (*p == ';')
            p++;
        else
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

        if (n <= 0)
            return -1;
        inpos = 0;
        inlen = (size_t)n;
    }
    return (unsigned char)inbuf[inpos++];
}

int main(int argc, char **argv)
{
    last_status = 0;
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
