/* SPDX-License-Identifier: GPL-2.0-only */
/* cat: copy files (or stdin when no arguments) to stdout. */
#include <qk.h>

static int cat_fd(int fd, const char *name)
{
    char buf[512];

    for (;;) {
        long n = qk_read(fd, buf, sizeof buf);

        if (n == -QK_EINTR)
            continue;
        if (n < 0) {
            qk_eputs("cat: ");
            qk_eputs(name);
            qk_eputs(": ");
            qk_eputs(qk_strerror(n));
            qk_eputs("\n");
            return 1;
        }
        if (n == 0)
            return 0;
        qk_putn(1, buf, (unsigned long)n);
    }
}

int main(int argc, char **argv)
{
    int status = 0;

    if (argc < 2)
        return cat_fd(0, "stdin");
    for (int i = 1; i < argc; i++) {
        int fd = qk_open(argv[i], QK_O_RDONLY);

        if (fd < 0) {
            qk_eputs("cat: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(fd));
            qk_eputs("\n");
            status = 1;
            continue;
        }
        if (cat_fd(fd, argv[i]) != 0)
            status = 1;
        qk_close(fd);
    }
    return status;
}
