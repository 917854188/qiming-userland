/* SPDX-License-Identifier: GPL-2.0-only */
/* grep: print lines containing a pattern. */
#include <qk.h>

struct opts {
    const char *pattern;
    int invert;
    int number;
    int show_name;
};

static int contains(const char *hay, const char *needle)
{
    if (needle[0] == '\0')
        return 1;
    for (; *hay; hay++) {
        const char *h = hay;
        const char *n = needle;

        while (*h && *n && *h == *n) {
            h++;
            n++;
        }
        if (*n == '\0')
            return 1;
    }
    return 0;
}

static void print_match(const struct opts *o, const char *name,
                        unsigned long lineno, const char *line)
{
    if (o->show_name && name) {
        qk_puts(name);
        qk_putn(1, ":", 1);
    }
    if (o->number)
        qk_printf("%lu:", lineno);
    qk_puts(line);
    qk_putn(1, "\n", 1);
}

static int grep_fd(int fd, const char *name, const struct opts *o)
{
    char line[512];
    unsigned long len = 0, lineno = 0;
    int matched = 0;
    char buf[256];

    for (;;) {
        long n = qk_read(fd, buf, sizeof buf);

        if (n < 0) {
            qk_eputs("grep: ");
            qk_eputs(name ? name : "stdin");
            qk_eputs(": ");
            qk_eputs(qk_strerror(n));
            qk_eputs("\n");
            return 2;
        }
        if (n == 0) {
            if (len > 0) {
                int hit;

                lineno++;
                line[len] = '\0';
                hit = contains(line, o->pattern) != 0;
                if (o->invert)
                    hit = !hit;
                if (hit) {
                    matched = 1;
                    print_match(o, name, lineno, line);
                }
            }
            break;
        }
        for (long i = 0; i < n; i++) {
            char ch = buf[i];

            if (ch == '\n') {
                int hit;

                lineno++;
                line[len] = '\0';
                hit = contains(line, o->pattern) != 0;
                if (o->invert)
                    hit = !hit;
                if (hit) {
                    matched = 1;
                    print_match(o, name, lineno, line);
                }
                len = 0;
            } else if (len < sizeof line - 1) {
                line[len++] = ch;
            }
        }
    }
    return matched ? 0 : 1;
}

int main(int argc, char **argv)
{
    struct opts o = {0, 0, 0, 0};
    int status = 0;
    int i = 1;

    for (; i < argc && argv[i][0] == '-' && argv[i][1] != '\0'; i++) {
        if (argv[i][1] == '-' && argv[i][2] == '\0')
            break;
        for (const char *p = argv[i] + 1; *p; p++) {
            if (*p == 'v')
                o.invert = 1;
            else if (*p == 'n')
                o.number = 1;
            else {
                qk_eputs("usage: grep [-vn] PATTERN [FILE...]\n");
                return 2;
            }
        }
    }
    if (i >= argc) {
        qk_eputs("usage: grep [-vn] PATTERN [FILE...]\n");
        return 2;
    }
    o.pattern = argv[i++];
    int files = argc - i;

    if (files == 0)
        return grep_fd(0, 0, &o);
    o.show_name = files > 1;
    for (; i < argc; i++) {
        int fd;

        if (strcmp(argv[i], "-") == 0)
            fd = 0;
        else
            fd = qk_open(argv[i], QK_O_RDONLY);
        if (fd < 0) {
            qk_eputs("grep: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(fd));
            qk_eputs("\n");
            status = 2;
            continue;
        }
        int r = grep_fd(fd, argv[i], &o);

        if (r == 2)
            status = 2;
        else if (r == 1 && status == 0)
            status = 1;
        if (fd != 0)
            qk_close(fd);
    }
    return status;
}
