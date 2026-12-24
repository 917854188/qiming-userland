/* SPDX-License-Identifier: GPL-2.0-only */
/* uname: print system identification from the uname syscall. */
#include <qk.h>

static void put_field(const char *s, int *first)
{
    if (!*first)
        qk_puts(" ");
    qk_puts(s);
    *first = 0;
}

int main(int argc, char **argv)
{
    struct qk_utsname u;
    int all = 0, s = 0, n = 0, rel = 0, v = 0, m = 0;
    int r = qk_uname(&u);

    if (r < 0) {
        qk_eputs("uname: ");
        qk_eputs(qk_strerror(r));
        qk_eputs("\n");
        return 1;
    }
    if (argc == 1)
        s = 1;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];

        if (a[0] != '-' || a[1] == '\0') {
            qk_eputs("usage: uname [-asnrvm]\n");
            return 1;
        }
        for (int j = 1; a[j]; j++) {
            switch (a[j]) {
            case 'a': all = 1; break;
            case 's': s = 1; break;
            case 'n': n = 1; break;
            case 'r': rel = 1; break;
            case 'v': v = 1; break;
            case 'm': m = 1; break;
            default:
                qk_eputs("uname: unknown option -");
                qk_putn(2, a + j, 1);
                qk_eputs("\n");
                qk_eputs("usage: uname [-asnrvm]\n");
                return 1;
            }
        }
    }
    if (all)
        s = n = rel = v = m = 1;
    int first = 1;

    if (s)
        put_field(u.sysname, &first);
    if (n)
        put_field(u.nodename, &first);
    if (rel)
        put_field(u.release, &first);
    if (v)
        put_field(u.version, &first);
    if (m)
        put_field(u.machine, &first);
    qk_puts("\n");
    return 0;
}
