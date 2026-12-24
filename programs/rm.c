/* SPDX-License-Identifier: GPL-2.0-only */
/* rm: remove files via unlink(2). */
#include <qk.h>

int main(int argc, char **argv)
{
    int status = 0;

    if (argc < 2) {
        qk_eputs("usage: rm FILE...\n");
        return 1;
    }
    for (int i = 1; i < argc; i++) {
        int r = qk_unlink(argv[i]);

        if (r != 0) {
            qk_eputs("rm: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            status = 1;
        }
    }
    return status;
}
