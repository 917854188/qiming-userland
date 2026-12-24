/* SPDX-License-Identifier: GPL-2.0-only */
/* head: print the first lines (-n) or bytes (-c) of files (or stdin). */
#include <qk.h>

static int head_fd(int fd, const char *name, long limit, int bytes)
{
    char buf[512];

    for (;;) {
        long n = qk_read(fd, buf, sizeof buf);

        if (n < 0) {
            qk_eputs("head: ");
            qk_eputs(name);
            qk_eputs(": ");
            qk_eputs(qk_strerror(n));
            qk_eputs("\n");
            return 1;
        }
        if (n == 0)
            return 0;
        if (bytes) {
            long take = n < limit ? n : limit;

            if (take > 0)
                qk_putn(1, buf, (unsigned long)take);
            limit -= take;
            if (limit <= 0)
                return 0;
        } else {
            for (long i = 0; i < n; i++) {
                char c = buf[i];

                if (limit <= 0)
                    return 0;
                qk_putn(1, &c, 1);
                if (c == '\n')
                    limit--;
            }
        }
    }
}

int main(int argc, char **argv)
{
    long limit = 10;
    int bytes = 0;
    int status = 0;
    int i = 1;

    while (i < argc && argv[i][0] == '-') {
        if (argv[i][1] == 'n' || argv[i][1] == 'c') {
            int mode_bytes = argv[i][1] == 'c';

            if (argv[i][2] == '\0') {
                if (i + 1 >= argc) {
                    qk_eputs("head: option -n/-c needs a count\n");
                    return 1;
                }
                limit = qk_atoi(argv[i + 1]);
                bytes = mode_bytes;
                i += 2;
                continue;
            }
            limit = qk_atoi(argv[i] + 2);
            bytes = mode_bytes;
            i++;
            continue;
        }
        if (argv[i][1] >= '0' && argv[i][1] <= '9') {
            limit = qk_atoi(argv[i] + 1);
            bytes = 0;
            i++;
            continue;
        }
        if (argv[i][1] == '-' && argv[i][2] == '\0') {
            break;
        }
        qk_eputs("usage: head [-n COUNT | -c COUNT] [FILE...]\n");
        return 1;
    }
    if (limit < 0)
        limit = 0;
    if (i >= argc)
        return head_fd(0, "stdin", limit, bytes);
    int files = argc - i;

    for (; i < argc; i++) {
        int fd;

        if (strcmp(argv[i], "-") == 0)
            fd = 0;
        else
            fd = qk_open(argv[i], QK_O_RDONLY);
        if (fd < 0) {
            qk_eputs("head: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(fd));
            qk_eputs("\n");
            status = 1;
            continue;
        }
        if (files > 1) {
            if (i > argc - files)
                qk_putn(1, "\n", 1);
            qk_puts("==> ");
            qk_puts(argv[i]);
            qk_puts(" <==\n");
        }
        if (head_fd(fd, argv[i], limit, bytes) != 0)
            status = 1;
        if (fd != 0)
            qk_close(fd);
    }
    return status;
}
