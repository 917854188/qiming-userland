/* SPDX-License-Identifier: GPL-2.0-only */
/* chown: change a file's owner and group (numeric UID[:GID]). */
#include <qk.h>

static int parse_uid(const char *s, unsigned int *out, int allow_empty)
{
    unsigned int v = 0;
    int digits = 0;

    if (!*s && allow_empty) {
        *out = 0xffffffffu;
        return 0;
    }
    while (*s) {
        if (*s < '0' || *s > '9')
            return -1;
        v = v * 10u + (unsigned int)(*s - '0');
        digits++;
        s++;
    }
    if (digits == 0)
        return -1;
    *out = v;
    return 0;
}

int main(int argc, char **argv)
{
    unsigned int uid, gid = 0xffffffffu;
    int status = 0;
    const char *spec;

    if (argc < 3) {
        qk_eputs("chown: usage: chown UID[:GID] PATH...\n");
        return 2;
    }
    spec = argv[1];
    char user[32];
    unsigned long i = 0;

    while (spec[i] && spec[i] != ':' && i + 1 < sizeof(user)) {
        user[i] = spec[i];
        i++;
    }
    user[i] = '\0';
    if (parse_uid(user, &uid, 0) != 0) {
        qk_eputs("chown: invalid user: ");
        qk_eputs(spec);
        qk_eputs("\n");
        return 2;
    }
    if (spec[i] == ':') {
        if (parse_uid(spec + i + 1, &gid, 1) != 0) {
            qk_eputs("chown: invalid group: ");
            qk_eputs(spec);
            qk_eputs("\n");
            return 2;
        }
    }
    for (int j = 2; j < argc; j++) {
        int r = qk_chown(argv[j], uid, gid);

        if (r < 0) {
            qk_eputs("chown: ");
            qk_eputs(argv[j]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            status = 1;
        }
    }
    return status;
}
