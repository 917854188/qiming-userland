/* SPDX-License-Identifier: GPL-2.0-only */
/* wc: count lines, words and bytes. */
#include <qk.h>

struct counts {
    unsigned long lines;
    unsigned long words;
    unsigned long bytes;
};

static void print_counts(const struct counts *c, const char *name,
                         int lflag, int wflag, int cflag, int all)
{
    int first = 1;

    if (all || lflag) {
        qk_printf("%lu", c->lines);
        first = 0;
    }
    if (all || wflag) {
        qk_printf("%s%lu", first ? "" : " ", c->words);
        first = 0;
    }
    if (all || cflag) {
        qk_printf("%s%lu", first ? "" : " ", c->bytes);
        first = 0;
    }
    if (name && name[0] != '\0')
        qk_printf(" %s", name);
    qk_printf("\n");
}

static int wc_fd(int fd, const char *name, int lflag, int wflag, int cflag,
                 int all, struct counts *out)
{
    char buf[512];
    struct counts c = {0, 0, 0};
    int inword = 0;

    for (;;) {
        long n = qk_read(fd, buf, sizeof buf);

        if (n < 0) {
            qk_eputs("wc: ");
            qk_eputs(name ? name : "stdin");
            qk_eputs(": ");
            qk_eputs(qk_strerror(n));
            qk_eputs("\n");
            return 1;
        }
        if (n == 0)
            break;
        c.bytes += (unsigned long)n;
        for (long i = 0; i < n; i++) {
            char ch = buf[i];
            int ws = (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r'
                      || ch == '\v' || ch == '\f');

            if (ch == '\n')
                c.lines++;
            if (ws) {
                inword = 0;
            } else if (!inword) {
                inword = 1;
                c.words++;
            }
        }
    }
    if (out) {
        out->lines = c.lines;
        out->words = c.words;
        out->bytes = c.bytes;
    }
    print_counts(&c, name, lflag, wflag, cflag, all);
    return 0;
}

int main(int argc, char **argv)
{
    int lflag = 0, wflag = 0, cflag = 0;
    int status = 0;
    int i = 1;

    for (; i < argc && argv[i][0] == '-' && argv[i][1] != '\0'; i++) {
        for (const char *p = argv[i] + 1; *p; p++) {
            if (*p == 'l')
                lflag = 1;
            else if (*p == 'w')
                wflag = 1;
            else if (*p == 'c')
                cflag = 1;
            else {
                qk_eputs("usage: wc [-lwc] [FILE...]\n");
                return 1;
            }
        }
    }
    int all = !lflag && !wflag && !cflag;

    if (i >= argc)
        return wc_fd(0, 0, lflag, wflag, cflag, all, 0);
    int files = argc - i;
    struct counts total = {0, 0, 0};

    for (; i < argc; i++) {
        int fd;
        struct counts c = {0, 0, 0};

        if (strcmp(argv[i], "-") == 0)
            fd = 0;
        else
            fd = qk_open(argv[i], QK_O_RDONLY);
        if (fd < 0) {
            qk_eputs("wc: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(fd));
            qk_eputs("\n");
            status = 1;
            continue;
        }
        if (wc_fd(fd, argv[i], lflag, wflag, cflag, all, &c) != 0)
            status = 1;
        total.lines += c.lines;
        total.words += c.words;
        total.bytes += c.bytes;
        if (fd != 0)
            qk_close(fd);
    }
    if (files > 1)
        print_counts(&total, "total", lflag, wflag, cflag, all);
    return status;
}
