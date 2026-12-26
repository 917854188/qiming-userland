/* SPDX-License-Identifier: GPL-2.0-only */
/* mkdir: create directories via mkdir(2). */
#include <qk.h>

int main(int argc, char **argv)
{
    int status = 0;

    if (argc < 2) {
        qk_eputs("usage: mkdir DIR...\n");
        return 1;
    }
    for (int i = 1; i < argc; i++) {
        int r = qk_mkdir(argv[i]);

        if (r != 0) {
            qk_eputs("mkdir: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            status = 1;
        }
    }
    return status;
}
