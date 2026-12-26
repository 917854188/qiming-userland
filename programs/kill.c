/* SPDX-License-Identifier: GPL-2.0-only */
/* kill: send a signal to processes via kill(2). */
#include <qk.h>

static int signal_from_name(const char *s)
{
    static const struct {
        const char *name;
        int sig;
    } tab[] = {
        {"HUP", QK_SIGHUP},   {"INT", QK_SIGINT},   {"QUIT", QK_SIGQUIT},
        {"ILL", QK_SIGILL},   {"TRAP", QK_SIGTRAP}, {"ABRT", QK_SIGABRT},
        {"BUS", QK_SIGBUS},   {"FPE", QK_SIGFPE},   {"KILL", QK_SIGKILL},
        {"USR1", QK_SIGUSR1}, {"SEGV", QK_SIGSEGV}, {"PIPE", QK_SIGPIPE},
        {"ALRM", QK_SIGALRM}, {"TERM", QK_SIGTERM}, {"CHLD", QK_SIGCHLD},
        {"CONT", QK_SIGCONT}, {"STOP", QK_SIGSTOP}, {"TSTP", QK_SIGTSTP},
    };

    for (unsigned long i = 0; i < sizeof(tab) / sizeof(tab[0]); i++) {
        const char *a = s;
        const char *b = tab[i].name;
        while (*a && *a == *b) {
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0')
            return tab[i].sig;
    }
    return -1;
}

static int parse_signal(const char *opt)
{
    if (opt[0] >= '0' && opt[0] <= '9') {
        long v = qk_atoi(opt);
        if (v < 1 || v > 31)
            return -1;
        return (int)v;
    }
    return signal_from_name(opt);
}

int main(int argc, char **argv)
{
    int sig = QK_SIGTERM;
    int i = 1;
    int status = 0;

    if (i < argc && argv[i][0] == '-') {
        const char *o = argv[i] + 1;
        if (strcmp(argv[i], "--help") == 0) {
            qk_puts("usage: kill [-SIGNAL] PID...\n");
            qk_puts("  SIGNAL is a number (1..31) or a name such as TERM, KILL,\n");
            qk_puts("  INT, HUP, USR1, SEGV, CHLD, CONT, STOP, TSTP.  The default\n");
            qk_puts("  is TERM.\n");
            return 0;
        }
        if (strcmp(argv[i], "--list") == 0) {
            qk_puts("HUP INT QUIT ILL TRAP ABRT BUS FPE KILL USR1 SEGV\n");
            qk_puts("PIPE ALRM TERM CHLD CONT STOP TSTP\n");
            return 0;
        }
        sig = parse_signal(o);
        if (sig < 0) {
            qk_eputs("kill: unknown signal: ");
            qk_eputs(o);
            qk_eputs("\n");
            return 1;
        }
        i++;
    }
    if (i >= argc) {
        qk_eputs("usage: kill [-SIGNAL] PID...\n");
        return 1;
    }
    for (; i < argc; i++) {
        long pid = qk_atoi(argv[i]);
        long r = qk_kill(pid, sig);

        if (r != 0) {
            qk_eputs("kill: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            status = 1;
        }
    }
    return status;
}
