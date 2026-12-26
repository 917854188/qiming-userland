/* SPDX-License-Identifier: GPL-2.0-only */
/* cp: copy files. */
#include <qk.h>

static void cp_error(const char *what, const char *name, long err)
{
    qk_eputs("cp: ");
    if (name) {
        qk_eputs(name);
        qk_eputs(": ");
    } else {
        qk_eputs(what);
        qk_eputs(": ");
    }
    qk_eputs(qk_strerror(err));
    qk_eputs("\n");
}

int main(int argc, char **argv)
{
    char buf[512];
    int status = 0;

    if (argc != 3) {
        qk_eputs("usage: cp SOURCE DEST\n");
        return 1;
    }
    int in = qk_open(argv[1], QK_O_RDONLY);
    if (in < 0) {
        cp_error("open", argv[1], in);
        return 1;
    }
    int out = qk_open(argv[2], QK_O_WRONLY | QK_O_CREAT | QK_O_TRUNC);
    if (out < 0) {
        cp_error("open", argv[2], out);
        qk_close(in);
        return 1;
    }
    for (;;) {
        long n = qk_read(in, buf, sizeof buf);

        if (n < 0) {
            cp_error("read", argv[1], n);
            status = 1;
            break;
        }
        if (n == 0)
            break;
        long off = 0;

        while (off < n) {
            long w = qk_write(out, buf + off, (unsigned long)(n - off));

            if (w < 0) {
                cp_error("write", argv[2], w);
                status = 1;
                break;
            }
            off += w;
        }
        if (status != 0)
            break;
    }
    qk_close(in);
    qk_close(out);
    return status;
}
