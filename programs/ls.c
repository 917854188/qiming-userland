/* SPDX-License-Identifier: GPL-2.0-only */
/* ls: list ramfs directories using open/getdents64/stat. */
#include <qk.h>

struct ls_opts {
    int show_all;  /* -a: include . and .. */
    int long_fmt;  /* -l: print sizes */
};

static int join_path(char *out, unsigned long cap, const char *dir, const char *name)
{
    unsigned long dl = strlen(dir);
    unsigned long nl = strlen(name);
    int slash = !(dl > 0 && dir[dl - 1] == '/');
    unsigned long at = 0;

    if (dl + (unsigned long)slash + nl + 1 > cap)
        return -1;
    memcpy(out, dir, dl);
    at = dl;
    if (slash)
        out[at++] = '/';
    memcpy(out + at, name, nl + 1);
    return 0;
}

static int list_dir(const char *path, const struct ls_opts *opt)
{
    int fd = qk_open(path, QK_O_RDONLY);
    char buf[512];
    int status = 0;
    int col = 0;

    if (fd < 0) {
        qk_eputs("ls: ");
        qk_eputs(path);
        qk_eputs(": ");
        qk_eputs(qk_strerror(fd));
        qk_eputs("\n");
        return 1;
    }
    for (;;) {
        long n = qk_getdents64(fd, buf, sizeof buf);
        long off = 0;

        if (n < 0) {
            qk_eputs("ls: ");
            qk_eputs(path);
            qk_eputs(": ");
            qk_eputs(qk_strerror(n));
            qk_eputs("\n");
            status = 1;
            break;
        }
        if (n == 0)
            break;
        while (off < n) {
            struct qk_dirent64 *de = (struct qk_dirent64 *)(buf + off);

            if (de->d_reclen == 0)
                break;
            off += de->d_reclen;
            if (!opt->show_all &&
                (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0))
                continue;
            if (opt->long_fmt) {
                char full[256];
                struct qk_stat st;

                if (de->d_type == QK_DT_REG &&
                    join_path(full, sizeof full, path, de->d_name) == 0 &&
                    qk_stat(full, &st) == 0)
                    qk_printf("%8lu  %s\n", (unsigned long)st.st_size, de->d_name);
                else
                    qk_printf("%8s  %s\n", "-", de->d_name);
            } else {
                qk_puts(de->d_name);
                if (de->d_type == QK_DT_DIR)
                    qk_puts("/");
                col++;
                if (col >= 4) {
                    qk_puts("\n");
                    col = 0;
                } else {
                    qk_puts("  ");
                }
            }
        }
    }
    if (!opt->long_fmt && col > 0)
        qk_puts("\n");
    qk_close(fd);
    return status;
}

int main(int argc, char **argv)
{
    struct ls_opts opt = { 0, 0 };
    char *paths[16];
    int npaths = 0;
    int status = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-a") == 0) {
            opt.show_all = 1;
        } else if (strcmp(argv[i], "-l") == 0) {
            opt.long_fmt = 1;
        } else if (strcmp(argv[i], "-la") == 0 || strcmp(argv[i], "-al") == 0) {
            opt.show_all = 1;
            opt.long_fmt = 1;
        } else if (strcmp(argv[i], "--") == 0) {
            for (i++; i < argc && npaths < 16; i++)
                paths[npaths++] = argv[i];
            break;
        } else if (npaths < 16) {
            paths[npaths++] = argv[i];
        } else {
            qk_eputs("ls: too many arguments\n");
            return 2;
        }
    }
    if (npaths == 0) {
        static char dot[] = ".";
        paths[npaths++] = dot;
    }
    for (int i = 0; i < npaths; i++) {
        struct qk_stat st;
        int r = qk_stat(paths[i], &st);

        if (r < 0) {
            qk_eputs("ls: ");
            qk_eputs(paths[i]);
            qk_eputs(": ");
            qk_eputs(qk_strerror(r));
            qk_eputs("\n");
            status = 1;
            continue;
        }
        if (npaths > 1) {
            if (i > 0)
                qk_puts("\n");
            qk_puts(paths[i]);
            qk_puts(":\n");
        }
        if ((st.st_mode & 0170000) == QK_S_IFDIR) {
            if (list_dir(paths[i], &opt) != 0)
                status = 1;
        } else if (opt.long_fmt) {
            qk_printf("%8lu  %s\n", (unsigned long)st.st_size, paths[i]);
        } else {
            qk_puts(paths[i]);
            qk_puts("\n");
        }
    }
    return status;
}
