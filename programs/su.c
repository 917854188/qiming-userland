/* SPDX-License-Identifier: GPL-2.0-only */
/* su: switch user (reads /etc/passwd) and run a command or /bin/sh.
 * /bin/su is shipped setuid root (04755), so a non-root caller briefly
 * gains root in order to setuid() to the requested account.
 * "su --print-ids" just prints the effective uid/gid (used by permtest). */
#include <qk.h>

struct account {
    char name[32];
    unsigned int uid;
    unsigned int gid;
};

static int lookup_account(const char *name, struct account *acct)
{
    int fd = qk_open("/etc/passwd", QK_O_RDONLY);
    char buf[512];
    long n;

    if (fd < 0)
        return -1;
    n = qk_read(fd, buf, sizeof(buf) - 1);
    qk_close(fd);
    if (n <= 0)
        return -1;
    buf[n] = '\0';
    char *line = buf;
    while (*line) {
        char *end = line;
        while (*end && *end != '\n' && *end != '\r')
            end++;
        char save = *end;
        *end = '\0';
        char *fields[4];
        int nf = 0;
        char *p = line;

        fields[nf++] = p;
        while (*p && nf < 4) {
            if (*p == ':') {
                *p = '\0';
                fields[nf++] = p + 1;
            }
            p++;
        }
        if (nf >= 3 && strcmp(fields[0], name) == 0) {
            unsigned long v = 0;

            for (char *q = fields[2]; *q >= '0' && *q <= '9'; q++)
                v = v * 10 + (unsigned long)(*q - '0');
            acct->uid = (unsigned int)v;
            v = 0;
            if (nf >= 4)
                for (char *q = fields[3]; *q >= '0' && *q <= '9'; q++)
                    v = v * 10 + (unsigned long)(*q - '0');
            acct->gid = (unsigned int)v;
            for (unsigned long i = 0; name[i] && i + 1 < sizeof(acct->name); i++)
                acct->name[i] = name[i];
            *end = save;
            return 0;
        }
        *end = save;
        line = end;
        if (*line == '\n' || *line == '\r')
            line++;
    }
    return -1;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "--print-ids") == 0) {
        qk_printf("su: uid=%u gid=%u\n", qk_getuid(), qk_getgid());
        return 0;
    }
    const char *user = (argc >= 2) ? argv[1] : "root";
    char *cmd_argv[32];
    int cmd_argc = 0;
    struct account acct;

    if (lookup_account(user, &acct) != 0) {
        qk_eputs("su: unknown user: ");
        qk_eputs(user);
        qk_eputs("\n");
        return 1;
    }
    if (argc >= 3) {
        for (int i = 2; i < argc && cmd_argc < 31; i++)
            cmd_argv[cmd_argc++] = argv[i];
        cmd_argv[cmd_argc] = 0;
    } else {
        static char sh_path[] = "/bin/sh";
        cmd_argv[0] = sh_path;
        cmd_argv[1] = 0;
    }
    if (qk_setgid(acct.gid) != 0) {
        qk_eputs("su: setgid failed\n");
        return 1;
    }
    if (qk_setuid(acct.uid) != 0) {
        qk_eputs("su: setuid failed\n");
        return 1;
    }
    int r = qk_execve(cmd_argv[0], cmd_argv, 0);
    qk_eputs("su: exec ");
    qk_eputs(cmd_argv[0]);
    qk_eputs(": ");
    qk_eputs(qk_strerror(r));
    qk_eputs("\n");
    return 1;
}
