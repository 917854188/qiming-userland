/* SPDX-License-Identifier: GPL-2.0-only */
/* echo: write its arguments to stdout, separated by spaces. */
#include <qk.h>

int main(int argc, char **argv)
{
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
