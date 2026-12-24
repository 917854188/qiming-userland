/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * qpm: a small package manager prototype for QimingOS.
 *
 * Reads a repository directory (default /repo) containing index.json and
 * pool/<name>/<name>-<version>-<arch>.qpk (docs/package-format.md in the
 * kernel repository). A .qpk is a POSIX ustar archive whose first member is
 * meta.json, followed by payload/... files; payload paths are installed
 * relative to the root, and the installed file list is recorded under
 * /var/lib/qpm so that packages can be removed again.
 *
 * Commands:
 *   qpm [-r REPO] list
 *   qpm [-r REPO] info NAME
 *   qpm [-r REPO] install NAME
 *   qpm [-r REPO] remove NAME
 */
#include <qk.h>

#define QPM_MAX_QPK 65536
#define QPM_MAX_INDEX 8192
#define QPM_MAX_OBJ 2048

static unsigned char qpk_buf[QPM_MAX_QPK];
static char index_buf[QPM_MAX_INDEX];
static char obj_buf[QPM_MAX_OBJ];
static char meta_buf[1024];
static char files_buf[3072];
static char installed_buf[2048];

/* ---- SHA-256 (FIPS 180-4) ---- */

struct sha256 {
    unsigned int h[8];
    unsigned long long total;
    unsigned char buf[64];
    unsigned long buflen;
};

static const unsigned int sha_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
    0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
    0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
    0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

static unsigned int ror(unsigned int x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_block(struct sha256 *s, const unsigned char *p)
{
    unsigned int w[64];
    int i;
    for (i = 0; i < 16; i++)
        w[i] = ((unsigned int)p[i * 4] << 24) | ((unsigned int)p[i * 4 + 1] << 16) |
               ((unsigned int)p[i * 4 + 2] << 8) | (unsigned int)p[i * 4 + 3];
    for (i = 16; i < 64; i++) {
        unsigned int s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        unsigned int s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    unsigned int a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
    unsigned int e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
    for (i = 0; i < 64; i++) {
        unsigned int s1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25);
        unsigned int ch = (e & f) ^ ((~e) & g);
        unsigned int t1 = h + s1 + ch + sha_k[i] + w[i];
        unsigned int s0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22);
        unsigned int maj = (a & b) ^ (a & c) ^ (b & c);
        unsigned int t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d;
    s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}

static void sha256_init(struct sha256 *s)
{
    s->h[0] = 0x6a09e667u; s->h[1] = 0xbb67ae85u;
    s->h[2] = 0x3c6ef372u; s->h[3] = 0xa54ff53au;
    s->h[4] = 0x510e527fu; s->h[5] = 0x9b05688cu;
    s->h[6] = 0x1f83d9abu; s->h[7] = 0x5be0cd19u;
    s->total = 0;
    s->buflen = 0;
}

static void sha256_update(struct sha256 *s, const unsigned char *p, unsigned long n)
{
    s->total += n;
    while (n > 0) {
        unsigned long take = 64 - s->buflen;
        if (take > n)
            take = n;
        memcpy(s->buf + s->buflen, p, take);
        s->buflen += take;
        p += take;
        n -= take;
        if (s->buflen == 64) {
            sha256_block(s, s->buf);
            s->buflen = 0;
        }
    }
}

static void sha256_final(struct sha256 *s, char out[65])
{
    static const char hex[] = "0123456789abcdef";
    unsigned long long bits = s->total * 8;
    unsigned char pad = 0x80;
    int i;

    sha256_update(s, &pad, 1);
    pad = 0;
    while (s->buflen != 56)
        sha256_update(s, &pad, 1);
    unsigned char len[8];
    for (i = 0; i < 8; i++)
        len[i] = (unsigned char)(bits >> (56 - 8 * i));
    sha256_update(s, len, 8);
    for (i = 0; i < 8; i++) {
        unsigned int v = s->h[i];
        out[i * 8 + 0] = hex[(v >> 28) & 15];
        out[i * 8 + 1] = hex[(v >> 24) & 15];
        out[i * 8 + 2] = hex[(v >> 20) & 15];
        out[i * 8 + 3] = hex[(v >> 16) & 15];
        out[i * 8 + 4] = hex[(v >> 12) & 15];
        out[i * 8 + 5] = hex[(v >> 8) & 15];
        out[i * 8 + 6] = hex[(v >> 4) & 15];
        out[i * 8 + 7] = hex[v & 15];
    }
    out[64] = 0;
}

static void sha256_hex(const unsigned char *data, unsigned long n, char out[65])
{
    struct sha256 s;
    sha256_init(&s);
    sha256_update(&s, data, n);
    sha256_final(&s, out);
}

/* ---- small helpers ---- */

static const char *find_str(const char *hay, const char *needle)
{
    unsigned long n = strlen(needle);
    if (n == 0)
        return hay;
    while (*hay) {
        if (strncmp(hay, needle, n) == 0)
            return hay;
        hay++;
    }
    return 0;
}

static int write_all(int fd, const void *buf, unsigned long len)
{
    const char *p = (const char *)buf;
    while (len > 0) {
        long w = qk_write(fd, p, len);
        if (w <= 0)
            return w < 0 ? (int)w : -QK_EIO;
        p += w;
        len -= (unsigned long)w;
    }
    return 0;
}

static long read_file(const char *path, unsigned char *buf, unsigned long cap)
{
    int fd = qk_open(path, QK_O_RDONLY);
    if (fd < 0)
        return fd;
    unsigned long len = 0;
    while (len < cap) {
        long r = qk_read(fd, buf + len, cap - len);
        if (r < 0) {
            qk_close(fd);
            return r;
        }
        if (r == 0)
            break;
        len += (unsigned long)r;
    }
    qk_close(fd);
    return (long)len;
}

static int write_file(const char *path, const void *buf, unsigned long len)
{
    int fd = qk_open(path, QK_O_WRONLY | QK_O_CREAT | QK_O_TRUNC);
    if (fd < 0)
        return fd;
    int r = write_all(fd, buf, len);
    qk_close(fd);
    return r;
}

static void make_path(char *dst, int cap, const char *a, const char *b, const char *c)
{
    int n = 0;
    const char *parts[3];
    int i;
    parts[0] = a;
    parts[1] = b;
    parts[2] = c;
    for (i = 0; i < 3; i++) {
        const char *p = parts[i];
        if (!p || !*p)
            continue;
        if (n > 0 && dst[n - 1] != '/' && n < cap - 1)
            dst[n++] = '/';
        while (*p && n < cap - 1)
            dst[n++] = *p++;
    }
    dst[n] = 0;
}

static int mkdir_p(const char *path)
{
    char tmp[160];
    unsigned long i;
    if (strlen(path) >= sizeof(tmp))
        return -QK_ENAMETOOLONG;
    strcpy(tmp, path);
    for (i = 1; tmp[i]; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            int r = qk_mkdir(tmp);
            if (r < 0 && r != -QK_EEXIST)
                return r;
            tmp[i] = '/';
        }
    }
    int r = qk_mkdir(tmp);
    if (r < 0 && r != -QK_EEXIST)
        return r;
    return 0;
}

/* ---- minimal JSON field lookup (flat objects, string/number values) ---- */

static int json_str(const char *obj, const char *key, char *out, int cap)
{
    char pat[80];
    int n = 0;
    unsigned long i;
    pat[n++] = '"';
    for (i = 0; key[i] && n < 70; i++)
        pat[n++] = key[i];
    pat[n++] = '"';
    pat[n] = 0;
    const char *p = find_str(obj, pat);
    if (!p)
        return 0;
    p += n;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    if (*p != ':')
        return 0;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    if (*p != '"')
        return 0;
    p++;
    int o = 0;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\' && *p)
            c = *p++;
        if (o < cap - 1)
            out[o++] = c;
    }
    out[o] = 0;
    return 1;
}

static int json_num(const char *obj, const char *key, unsigned long *out)
{
    char pat[80];
    int n = 0;
    unsigned long i;
    pat[n++] = '"';
    for (i = 0; key[i] && n < 70; i++)
        pat[n++] = key[i];
    pat[n++] = '"';
    pat[n] = 0;
    const char *p = find_str(obj, pat);
    if (!p)
        return 0;
    p += n;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    if (*p != ':')
        return 0;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    if (*p < '0' || *p > '9')
        return 0;
    unsigned long v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (unsigned long)(*p - '0');
        p++;
    }
    *out = v;
    return 1;
}

/* Locate the package object with the given name inside index.json. */
static const char *index_find(const char *index, const char *name)
{
    const char *p = find_str(index, "\"packages\"");
    if (!p)
        return 0;
    p = strchr(p, '[');
    if (!p)
        return 0;
    p++;
    while (*p) {
        while (*p && *p != '{' && *p != ']')
            p++;
        if (*p != '{')
            return 0;
        const char *e = strchr(p, '}');
        if (!e)
            return 0;
        unsigned long len = (unsigned long)(e - p) + 1;
        if (len >= QPM_MAX_OBJ)
            return 0;
        memcpy(obj_buf, p, len);
        obj_buf[len] = 0;
        char nm[64];
        if (json_str(obj_buf, "name", nm, sizeof(nm)) && strcmp(nm, name) == 0)
            return obj_buf;
        p = e + 1;
    }
    return 0;
}

/* ---- ustar helpers ---- */

static unsigned long tar_octal(const unsigned char *p, int n)
{
    unsigned long v = 0;
    int i = 0;
    while (i < n && (p[i] == ' ' || p[i] == 0))
        i++;
    for (; i < n && p[i] >= '0' && p[i] <= '7'; i++)
        v = (v << 3) | (unsigned long)(p[i] - '0');
    return v;
}

static int tar_checksum_ok(const unsigned char *h)
{
    unsigned long sum = 0;
    int i;
    for (i = 0; i < 512; i++)
        sum += (i >= 148 && i < 156) ? ' ' : h[i];
    return sum == tar_octal(h + 148, 8);
}

static void tar_name(const unsigned char *h, char *out, int cap)
{
    char name[101];
    char prefix[156];
    memcpy(name, h, 100);
    name[100] = 0;
    memcpy(prefix, h + 345, 155);
    prefix[155] = 0;
    if (prefix[0])
        make_path(out, cap, prefix, name, 0);
    else
        strcpy(out, name);
}

/* Check a relative payload path: no leading '/', no empty, no ".." part. */
static int path_safe(const char *rel)
{
    if (!*rel || *rel == '/')
        return 0;
    if (strlen(rel) > 100)
        return 0;
    const char *p = rel;
    while (*p) {
        const char *q = p;
        while (*q && *q != '/')
            q++;
        unsigned long n = (unsigned long)(q - p);
        if (n == 0 || (n == 2 && p[0] == '.' && p[1] == '.'))
            return 0;
        if (n == 1 && p[0] == '.')
            return 0;
        if (*q == 0)
            break;
        p = q + 1;
        if (*p == 0)
            return 0;
    }
    return 1;
}

/* ---- commands ---- */

static const char *opt_repo = "/repo";

static int cmd_list(void)
{
    long n = read_file("/var/lib/qpm/installed", (unsigned char *)installed_buf,
                       sizeof(installed_buf) - 1);
    if (n < 0 && n != -QK_ENOENT) {
        qk_printf("qpm: cannot read installed list: %s\n", qk_strerror(n));
        return 1;
    }
    if (n <= 0) {
        qk_printf("qpm: no packages installed\n");
        return 0;
    }
    installed_buf[n] = 0;
    int shown = 0;
    char *p = installed_buf;
    while (*p) {
        char *e = strchr(p, '\n');
        if (e)
            *e = 0;
        if (*p) {
            qk_printf("%s\n", p);
            shown++;
        }
        if (!e)
            break;
        p = e + 1;
    }
    if (shown == 0)
        qk_printf("qpm: no packages installed\n");
    return 0;
}

static int load_index(void)
{
    char path[160];
    make_path(path, sizeof(path), opt_repo, "index.json", 0);
    long n = read_file(path, (unsigned char *)index_buf, sizeof(index_buf) - 1);
    if (n < 0) {
        qk_printf("qpm: %s: %s\n", path, qk_strerror(n));
        return -1;
    }
    index_buf[n] = 0;
    return 0;
}

static int cmd_info(const char *name)
{
    if (load_index() < 0)
        return 1;
    const char *entry = index_find(index_buf, name);
    if (!entry) {
        qk_printf("qpm: %s: package not found\n", name);
        return 1;
    }
    char version[32], arch[32], summary[128], sha[80];
    unsigned long size = 0;
    version[0] = arch[0] = summary[0] = sha[0] = 0;
    json_str(entry, "version", version, sizeof(version));
    json_str(entry, "arch", arch, sizeof(arch));
    json_str(entry, "summary", summary, sizeof(summary));
    json_str(entry, "sha256", sha, sizeof(sha));
    json_num(entry, "size", &size);
    qk_printf("name: %s\n", name);
    qk_printf("version: %s\n", version);
    qk_printf("arch: %s\n", arch);
    qk_printf("summary: %s\n", summary);
    qk_printf("size: %lu\n", size);
    qk_printf("sha256: %s\n", sha);
    return 0;
}

static int cmd_install(const char *name)
{
    if (load_index() < 0)
        return 1;
    const char *entry = index_find(index_buf, name);
    if (!entry) {
        qk_printf("qpm: %s: package not found\n", name);
        return 1;
    }
    char version[32], arch[32], want_sha[80];
    version[0] = arch[0] = want_sha[0] = 0;
    json_str(entry, "version", version, sizeof(version));
    json_str(entry, "arch", arch, sizeof(arch));
    json_str(entry, "sha256", want_sha, sizeof(want_sha));
    if (!version[0] || !arch[0]) {
        qk_printf("qpm: %s: malformed index entry\n", name);
        return 1;
    }

    char qpk_name[160], qpk_path[256];
    qk_printf("qpm: fetching %s %s (%s)\n", name, version, arch);
    /* qpk_name = <name>-<version>-<arch>.qpk */
    {
        int n = 0;
        const char *parts[5];
        int i;
        parts[0] = name; parts[1] = "-"; parts[2] = version; parts[3] = "-"; parts[4] = arch;
        for (i = 0; i < 5; i++) {
            const char *p = parts[i];
            while (*p && n < (int)sizeof(qpk_name) - 6)
                qpk_name[n++] = *p++;
        }
        const char *ext = ".qpk";
        while (*ext && n < (int)sizeof(qpk_name) - 1)
            qpk_name[n++] = *ext++;
        qpk_name[n] = 0;
    }
    make_path(qpk_path, sizeof(qpk_path), opt_repo, "pool", name);
    {
        char full[256];
        make_path(full, sizeof(full), qpk_path, qpk_name, 0);
        strcpy(qpk_path, full);
    }

    long plen = read_file(qpk_path, qpk_buf, sizeof(qpk_buf));
    if (plen < 0) {
        qk_printf("qpm: %s: %s\n", qpk_path, qk_strerror(plen));
        return 1;
    }
    if (want_sha[0]) {
        char got[65];
        sha256_hex(qpk_buf, (unsigned long)plen, got);
        if (strcmp(got, want_sha) != 0) {
            qk_printf("qpm: %s: checksum mismatch\n", name);
            return 1;
        }
    }

    /* First pass: validate members, read meta.json, hash the payload. */
    long off = 0;
    int meta_seen = 0, payload_count = 0;
    char meta_name[64], meta_phash[80];
    unsigned long payload_size = 0;
    meta_name[0] = meta_phash[0] = 0;
    struct sha256 ps;
    sha256_init(&ps);
    while (off + 512 <= plen) {
        const unsigned char *h = qpk_buf + off;
        int zero = 1, i;
        for (i = 0; i < 512; i++) {
            if (h[i]) {
                zero = 0;
                break;
            }
        }
        if (zero)
            break;
        if (!tar_checksum_ok(h)) {
            qk_printf("qpm: %s: bad tar header\n", qpk_path);
            return 1;
        }
        unsigned long size = tar_octal(h + 124, 12);
        long data = off + 512;
        if (data + (long)size > plen || size > (unsigned long)QPM_MAX_QPK) {
            qk_printf("qpm: %s: truncated archive\n", qpk_path);
            return 1;
        }
        char mname[160];
        tar_name(h, mname, sizeof(mname));
        if (strcmp(mname, "meta.json") == 0) {
            if (size >= sizeof(meta_buf)) {
                qk_printf("qpm: %s: meta.json too large\n", name);
                return 1;
            }
            memcpy(meta_buf, qpk_buf + data, size);
            meta_buf[size] = 0;
            json_str(meta_buf, "name", meta_name, sizeof(meta_name));
            json_str(meta_buf, "payload_sha256", meta_phash, sizeof(meta_phash));
            meta_seen = 1;
        } else if (strncmp(mname, "payload/", 8) == 0) {
            if (!path_safe(mname + 8)) {
                qk_printf("qpm: %s: unsafe payload path %s\n", name, mname + 8);
                return 1;
            }
            sha256_update(&ps, qpk_buf + data, size);
            payload_size += size;
            payload_count++;
        }
        off = data + (long)((size + 511) & ~511UL);
    }
    if (!meta_seen) {
        qk_printf("qpm: %s: meta.json missing\n", name);
        return 1;
    }
    if (strcmp(meta_name, name) != 0) {
        qk_printf("qpm: %s: package name mismatch (%s)\n", name, meta_name);
        return 1;
    }
    if (meta_phash[0]) {
        char got[65];
        sha256_final(&ps, got);
        if (strcmp(got, meta_phash) != 0) {
            qk_printf("qpm: %s: payload checksum mismatch\n", name);
            return 1;
        }
    }

    /* Second pass: create directories and install the payload files. */
    int r = mkdir_p("/var/lib/qpm");
    if (r < 0) {
        qk_printf("qpm: /var/lib/qpm: %s\n", qk_strerror(r));
        return 1;
    }
    files_buf[0] = 0;
    unsigned long files_len = 0;
    int installed_files = 0;
    off = 0;
    while (off + 512 <= plen) {
        const unsigned char *h = qpk_buf + off;
        int zero = 1, i;
        for (i = 0; i < 512; i++) {
            if (h[i]) {
                zero = 0;
                break;
            }
        }
        if (zero)
            break;
        unsigned long size = tar_octal(h + 124, 12);
        long data = off + 512;
        char mname[160];
        tar_name(h, mname, sizeof(mname));
        if (strncmp(mname, "payload/", 8) == 0) {
            const char *rel = mname + 8;
            unsigned char type = h[156];
            if (type == '5' || size == 0) {
                /* directory entry or empty file: create directories only */
                char dest[160];
                make_path(dest, sizeof(dest), "/", rel, 0);
                r = mkdir_p(dest);
                if (r < 0) {
                    qk_printf("qpm: %s: %s\n", dest, qk_strerror(r));
                    return 1;
                }
            } else {
                char dest[160];
                make_path(dest, sizeof(dest), "/", rel, 0);
                /* ensure the parent directory exists */
                char dir[160];
                strcpy(dir, dest);
                char *slash = 0;
                char *p = dir + 1;
                while (*p) {
                    if (*p == '/')
                        slash = p;
                    p++;
                }
                if (slash) {
                    *slash = 0;
                    r = mkdir_p(dir);
                    if (r < 0) {
                        qk_printf("qpm: %s: %s\n", dir, qk_strerror(r));
                        return 1;
                    }
                }
                r = write_file(dest, qpk_buf + data, size);
                if (r < 0) {
                    qk_printf("qpm: %s: %s\n", dest, qk_strerror(r));
                    return 1;
                }
                installed_files++;
                unsigned long dn = strlen(dest);
                if (files_len + dn + 2 < sizeof(files_buf)) {
                    memcpy(files_buf + files_len, dest, dn);
                    files_len += dn;
                    files_buf[files_len++] = '\n';
                    files_buf[files_len] = 0;
                }
            }
        }
        off = data + (long)((size + 511) & ~511UL);
    }

    /* Record the file list and the installed package. */
    char files_path[200], installed_path[200], files_name[64];
    {
        int n = 0;
        const char *p = name;
        while (*p && n < (int)sizeof(files_name) - 8)
            files_name[n++] = *p++;
        const char *ext = ".files";
        while (*ext && n < (int)sizeof(files_name) - 1)
            files_name[n++] = *ext++;
        files_name[n] = 0;
    }
    make_path(files_path, sizeof(files_path), "/var/lib/qpm", files_name, 0);
    make_path(installed_path, sizeof(installed_path), "/var/lib/qpm", "installed", 0);
    r = write_file(files_path, files_buf, files_len);
    if (r < 0) {
        qk_printf("qpm: %s: %s\n", files_path, qk_strerror(r));
        return 1;
    }
    long in = read_file(installed_path, (unsigned char *)installed_buf,
                        sizeof(installed_buf) - 1);
    if (in < 0 && in != -QK_ENOENT) {
        qk_printf("qpm: %s: %s\n", installed_path, qk_strerror(in));
        return 1;
    }
    if (in < 0)
        in = 0;
    installed_buf[in] = 0;
    unsigned long ilen = (unsigned long)in;
    if (ilen > 0 && installed_buf[ilen - 1] != '\n' && ilen + 1 < sizeof(installed_buf))
        installed_buf[ilen++] = '\n';
    char line[96];
    int ln = 0;
    {
        const char *p = name;
        while (*p && ln < 60)
            line[ln++] = *p++;
        line[ln++] = ' ';
        p = version;
        while (*p && ln < 90)
            line[ln++] = *p++;
        line[ln++] = '\n';
        line[ln] = 0;
    }
    if (ilen + (unsigned long)ln < sizeof(installed_buf)) {
        memcpy(installed_buf + ilen, line, (unsigned long)ln);
        ilen += (unsigned long)ln;
        installed_buf[ilen] = 0;
    }
    r = write_file(installed_path, installed_buf, ilen);
    if (r < 0) {
        qk_printf("qpm: %s: %s\n", installed_path, qk_strerror(r));
        return 1;
    }

    qk_printf("qpm: installed %s %s (%d files, %lu bytes)\n",
              name, version, installed_files, payload_size);
    (void)payload_count;
    return 0;
}

static int cmd_remove(const char *name)
{
    long in = read_file("/var/lib/qpm/installed", (unsigned char *)installed_buf,
                        sizeof(installed_buf) - 1);
    if (in < 0) {
        if (in == -QK_ENOENT) {
            qk_printf("qpm: %s: not installed\n", name);
            return 1;
        }
        qk_printf("qpm: cannot read installed list: %s\n", qk_strerror(in));
        return 1;
    }
    installed_buf[in] = 0;
    static char kept_buf[2048];
    unsigned long kept = 0;
    int removed = 0;
    char version[32];
    version[0] = 0;
    {
        char *p = installed_buf;
        while (*p) {
            char *e = strchr(p, '\n');
            unsigned long len = e ? (unsigned long)(e - p) : strlen(p);
            char line[128];
            if (len >= sizeof(line))
                len = sizeof(line) - 1;
            memcpy(line, p, len);
            line[len] = 0;
            unsigned long nl = strlen(name);
            if (!removed && strncmp(line, name, nl) == 0 && line[nl] == ' ') {
                const char *v = line + nl + 1;
                unsigned long i = 0;
                while (v[i] && i < sizeof(version) - 1) {
                    version[i] = v[i];
                    i++;
                }
                version[i] = 0;
                removed = 1;
            } else if (len > 0 && kept + len + 1 < sizeof(kept_buf)) {
                memcpy(kept_buf + kept, line, len);
                kept += len;
                kept_buf[kept++] = '\n';
            }
            if (!e)
                break;
            p = e + 1;
        }
    }
    if (!removed) {
        qk_printf("qpm: %s: not installed\n", name);
        return 1;
    }

    char files_path[200], files_name[64];
    {
        int n = 0;
        const char *p = name;
        while (*p && n < (int)sizeof(files_name) - 8)
            files_name[n++] = *p++;
        const char *ext = ".files";
        while (*ext && n < (int)sizeof(files_name) - 1)
            files_name[n++] = *ext++;
        files_name[n] = 0;
    }
    make_path(files_path, sizeof(files_path), "/var/lib/qpm", files_name, 0);
    long fl = read_file(files_path, (unsigned char *)files_buf, sizeof(files_buf) - 1);
    if (fl > 0) {
        files_buf[fl] = 0;
        char *p = files_buf;
        while (*p) {
            char *e = strchr(p, '\n');
            if (e)
                *e = 0;
            if (*p) {
                int r = qk_unlink(p);
                if (r < 0 && r != -QK_ENOENT) {
                    qk_printf("qpm: %s: %s\n", p, qk_strerror(r));
                    return 1;
                }
            }
            if (!e)
                break;
            p = e + 1;
        }
        qk_unlink(files_path);
    }
    int r = write_file("/var/lib/qpm/installed", kept_buf, kept);
    if (r < 0) {
        qk_printf("qpm: installed list: %s\n", qk_strerror(r));
        return 1;
    }
    if (version[0])
        qk_printf("qpm: removed %s %s\n", name, version);
    else
        qk_printf("qpm: removed %s\n", name);
    return 0;
}

static void usage(void)
{
    qk_printf("usage: qpm [-r REPO] list|info NAME|install NAME|remove NAME\n");
}

int main(int argc, char **argv)
{
    int i = 1;
    if (i + 1 < argc && strcmp(argv[i], "-r") == 0) {
        opt_repo = argv[i + 1];
        i += 2;
    }
    if (i >= argc) {
        usage();
        return 2;
    }
    const char *cmd = argv[i];
    if (strcmp(cmd, "list") == 0) {
        if (i + 1 != argc) {
            usage();
            return 2;
        }
        return cmd_list();
    }
    if (strcmp(cmd, "info") == 0 || strcmp(cmd, "install") == 0 ||
        strcmp(cmd, "remove") == 0) {
        if (i + 2 != argc) {
            usage();
            return 2;
        }
        const char *name = argv[i + 1];
        if (strcmp(cmd, "info") == 0)
            return cmd_info(name);
        if (strcmp(cmd, "install") == 0)
            return cmd_install(name);
        return cmd_remove(name);
    }
    usage();
    return 2;
}
