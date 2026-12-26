/* SPDX-License-Identifier: GPL-2.0-only */
/* chmod: change a file's permission bits (octal mode). */
#include <qk.h>

static int parse_octal(const char *s, unsigned int *out)
{
    unsigned int v = 0;
    int digits = 0;

    while (*s) {
        if (*s < '0' || *s > '7')
            return -1;
        v = (v << 3) | (unsigned int)(*s - '0');
        digits++;
        s++;
    }
    if (digits == 0 || digits > 4)
        return -1;
    *out = v;
    return 0;
}

int main(int argc, char **argv)
{
    unsigned int mode;
    int status = 0;

    if (argc < 3) {
        qk_eputs("chmod: usage: chmod MODE PATH...\n");
        return 2;
    }
    if (parse_octal(argv[1], &mode) != 0) {
        qk_eputs("chmod: invalid mode: ");
        qk_eputs(argv[1]);
        qk_eputs("\n");
        return 2;
    }
    for (int i = 2; i < argc; i++) {
        int r = qk_chmod(argv[i], mode);

        if (r < 0) {
            qk_eputs("chmod: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            status = 1;
        }
    }
    return status;
}
