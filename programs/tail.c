/* SPDX-License-Identifier: GPL-2.0-only */
/* tail: print the last lines of a file (or standard input). */
#include <qk.h>

static int tail_fd(int fd, const char *name, int n)
{
    static char buf[65536];
    unsigned long len = 0;

    for (;;) {
        if (len == sizeof(buf)) {
            memmove(buf, buf + 1, sizeof(buf) - 1);
            len--;
        }
        long r = qk_read(fd, buf + len, (unsigned long)(sizeof(buf) - len));

        if (r < 0) {
            qk_eputs("tail: ");
            qk_eputs(name);
            qk_eputs(": ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            return 1;
        }
        if (r == 0)
            break;
        len += (unsigned long)r;
    }
    if (n <= 0 || len == 0)
        return 0;

    unsigned long total = len;
    unsigned long end = total;

    if (buf[end - 1] == '\n')
        end--;
    unsigned long start = 0;
    int lines = 1;
    unsigned long i = end;

    while (i > 0) {
        i--;
        if (buf[i] == '\n') {
            if (lines == n) {
                start = i + 1;
                break;
            }
            lines++;
        }
    }
    qk_putn(1, buf + start, total - start);
    return 0;
}

int main(int argc, char **argv)
{
    int n = 10;
    int arg = 1;
    int status = 0;

    while (arg < argc && argv[arg][0] == '-' && argv[arg][1] != '\0') {
        const char *opt = argv[arg];

        if (opt[1] == 'n') {
            const char *num = opt + 2;

            if (*num == '\0') {
                arg++;
                if (arg >= argc) {
                    qk_eputs("tail: option -n needs a count\n");
                    qk_eputs("usage: tail [-n COUNT] [FILE...]\n");
                    return 1;
                }
                num = argv[arg];
            }
            n = (int)qk_atoi(num);
            if (n < 0) {
                qk_eputs("tail: invalid count\n");
                return 1;
            }
            arg++;
        } else {
            qk_eputs("tail: unknown option ");
            qk_eputs(opt);
            qk_eputs("\n");
            qk_eputs("usage: tail [-n COUNT] [FILE...]\n");
            return 1;
        }
    }
    if (arg >= argc)
        return tail_fd(0, "stdin", n);
    for (; arg < argc; arg++) {
        int fd = qk_open(argv[arg], QK_O_RDONLY);

        if (fd < 0) {
            qk_eputs("tail: ");
            qk_eputs(argv[arg]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(fd));
            qk_eputs("\n");
            status = 1;
            continue;
        }
        if (tail_fd(fd, argv[arg], n) != 0)
            status = 1;
        qk_close(fd);
    }
    return status;
}
