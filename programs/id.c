/* SPDX-License-Identifier: GPL-2.0-only */
/* id: print the numeric user/group ids and their /etc/passwd names. */
#include <qk.h>

static int lookup_name(int want_gid, unsigned int id, char *out,
                       unsigned long cap)
{
    int fd = qk_open("/etc/passwd", QK_O_RDONLY);
    char buf[512];
    long n;

    if (fd < 0)
        return 0;
    n = qk_read(fd, buf, sizeof(buf) - 1);
    qk_close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';
    char *line = buf;
    while (*line) {
        char *end = line;
        while (*end && *end != '\n' && *end != '\r')
            end++;
        char save = *end;
        *end = '\0';
        char *fields[4];
        int nf = 0;
        char *p = line;

        fields[nf++] = p;
        while (*p && nf < 4) {
            if (*p == ':') {
                *p = '\0';
                fields[nf++] = p + 1;
            }
            p++;
        }
        if (nf >= 4) {
            unsigned long v = 0;
            char *q = want_gid ? fields[3] : fields[2];

            while (*q >= '0' && *q <= '9') {
                v = v * 10 + (unsigned long)(*q - '0');
                q++;
            }
            if ((unsigned int)v == id) {
                unsigned long i = 0;

                while (fields[0][i] && i + 1 < cap) {
                    out[i] = fields[0][i];
                    i++;
                }
                out[i] = '\0';
                *end = save;
                return 1;
            }
        }
        *end = save;
        line = end;
        if (*line == '\n' || *line == '\r')
            line++;
    }
    return 0;
}

int main(int argc, char **argv)
{
    char uname[32], gname[32];
    unsigned int uid = qk_getuid();
    unsigned int gid = qk_getgid();

    (void)argc;
    (void)argv;
    if (lookup_name(0, uid, uname, sizeof(uname)))
        qk_printf("uid=%u(%s) ", uid, uname);
    else
        qk_printf("uid=%u ", uid);
    if (lookup_name(1, gid, gname, sizeof(gname)))
        qk_printf("gid=%u(%s)\n", gid, gname);
    else
        qk_printf("gid=%u\n", gid);
    return 0;
}
