/* SPDX-License-Identifier: GPL-2.0-only */
/* touch: create files (or make sure they exist). */
#include <qk.h>

int main(int argc, char **argv)
{
    int status = 0;

    if (argc < 2) {
        qk_eputs("usage: touch FILE...\n");
        return 1;
    }
    for (int i = 1; i < argc; i++) {
        int fd = qk_open(argv[i], QK_O_WRONLY | QK_O_CREAT);

        if (fd < 0) {
            qk_eputs("touch: ");
            qk_eputs(argv[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(fd));
            qk_eputs("\n");
            status = 1;
            continue;
        }
        qk_close(fd);
    }
    return status;
}
