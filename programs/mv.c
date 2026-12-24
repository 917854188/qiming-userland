/* SPDX-License-Identifier: GPL-2.0-only */
/* mv: rename a file, falling back to copy + unlink across filesystems. */
#include <qk.h>

static void put_err(const char *msg, const char *path, long err)
{
    qk_eputs("mv: ");
    qk_eputs(path);
    qk_eputs(": ");
    qk_eputs(msg ? msg : qk_strerror(err));
    qk_eputs("\n");
}

static int copy_file(const char *src, const char *dst)
{
    int in = qk_open(src, QK_O_RDONLY);

    if (in < 0)
        return in;
    int out = qk_open(dst, QK_O_WRONLY | QK_O_CREAT | QK_O_TRUNC);
    if (out < 0) {
        qk_close(in);
        return out;
    }
    char buf[512];
    for (;;) {
        long n = qk_read(in, buf, sizeof(buf));

        if (n < 0) {
            qk_close(in);
            qk_close(out);
            return (int)n;
        }
        if (n == 0)
            break;
        long off = 0;

        while (off < n) {
            long w = qk_write(out, buf + off, (unsigned long)(n - off));

            if (w <= 0) {
                qk_close(in);
                qk_close(out);
                return w < 0 ? (int)w : -QK_ENOSPC;
            }
            off += w;
        }
    }
    qk_close(in);
    qk_close(out);
    return qk_unlink(src);
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        qk_eputs("usage: mv SOURCE DEST\n");
        return 1;
    }
    int r = qk_rename(argv[1], argv[2]);

    if (r == -QK_EXDEV)
        r = copy_file(argv[1], argv[2]);
    if (r < 0) {
        put_err(0, argv[1], r);
        return 1;
    }
    return 0;
}
