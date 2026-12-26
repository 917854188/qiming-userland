/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * wget: fetch an HTTP/1.0 resource over a TCP socket (M5 slice 5.1).
 *
 *   wget http://HOST[:PORT]/PATH [OUTFILE]
 *
 * HOST is a dotted-quad IPv4 address or a host name resolved with
 * gethostbyname() (/etc/hosts or the DNS server configured by DHCP).
 * The body is written to OUTFILE (created/truncated) or to standard output
 * when no file is given.  A minimal HTTP/1.0 GET is sent with
 * "Connection: close" and the response is read until the server closes the
 * connection.  Only a 200 status is treated as success.
 */
#include <qk.h>

static int parse_ip(const char *s, unsigned int *out, const char **end)
{
    unsigned int ip = 0;
    unsigned int cur = 0;
    int parts = 0;
    int digits = 0;

    while ((*s >= '0' && *s <= '9') || *s == '.') {
        if (*s == '.') {
            if (!digits || ++parts > 3)
                return -1;
            ip = (ip << 8) | cur;
            cur = 0;
            digits = 0;
        } else {
            cur = cur * 10 + (unsigned int)(*s - '0');
            if (cur > 255)
                return -1;
            digits++;
        }
        s++;
    }
    if (parts != 3 || !digits)
        return -1;
    ip = (ip << 8) | cur;
    *out = ip;
    *end = s;
    return 0;
}

static int parse_port(const char *s, const char **end)
{
    int port = 0;
    int digits = 0;

    while (*s >= '0' && *s <= '9') {
        port = port * 10 + (*s - '0');
        if (port > 65535)
            return -1;
        digits++;
        s++;
    }
    if (!digits || port == 0)
        return -1;
    *end = s;
    return port;
}

static const char *skip_scheme(const char *url)
{
    static const char http[] = "http://";

    for (int i = 0; i < 7; i++) {
        if (url[i] != http[i])
            return 0;
    }
    return url + 7;
}

static void put_uint(char *buf, int *len, unsigned int v)
{
    char tmp[12];
    int n = 0;
    if (v == 0) {
        buf[(*len)++] = '0';
        return;
    }
    while (v > 0) {
        tmp[n++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (n > 0)
        buf[(*len)++] = tmp[--n];
}

static int write_all(int fd, const char *buf, unsigned long len)
{
    while (len > 0) {
        long w = qk_write(fd, buf, len);
        if (w <= 0)
            return -1;
        buf += w;
        len -= (unsigned long)w;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *url, *host_start, *p, *path;
    const char *end;
    unsigned int ip = 0;
    int port = 80;
    const char *out_path = 0;
    int out_fd = 1;
    int sock;
    struct qk_sockaddr_in addr;
    char req[512];
    int req_len = 0;
    char hdr[2048];
    int hdr_len = 0;
    int hdr_end = -1;
    long total = 0;
    int status = 0;

    if (argc < 2 || argc > 3) {
        qk_eputs("wget: usage: wget http://HOST[:PORT]/PATH [OUTFILE]\n");
        return 2;
    }
    url = argv[1];
    if (argc == 3)
        out_path = argv[2];

    host_start = skip_scheme(url);
    if (!host_start) {
        qk_eputs("wget: only http:// URLs are supported\n");
        return 2;
    }
    if (parse_ip(host_start, &ip, &end) != 0) {
        char host[256];
        int hl = 0;
        const char *q = host_start;
        while (*q && *q != ':' && *q != '/' && hl < (int)sizeof(host) - 1) {
            host[hl++] = *q++;
        }
        host[hl] = '\0';
        if (hl == 0) {
            qk_eputs("wget: invalid host name (use http://HOST[:PORT]/PATH)\n");
            return 2;
        }
        {
            unsigned int netip = 0;
            int hr = qk_gethostbyname(host, &netip);
            if (hr != 0) {
                qk_printf("wget: %s: %s\n", host, qk_strerror(hr));
                return 1;
            }
            ip = qk_htonl(netip);
        }
        end = q;
    }
    p = end;
    if (*p == ':') {
        p++;
        port = parse_port(p, &end);
        if (port < 0) {
            qk_eputs("wget: invalid port\n");
            return 2;
        }
        p = end;
    }
    if (*p == '/') {
        path = p;
    } else if (*p == '\0') {
        path = "/";
    } else {
        qk_eputs("wget: invalid URL\n");
        return 2;
    }

    sock = (int)qk_socket(QK_AF_INET, QK_SOCK_STREAM, 0);
    if (sock < 0) {
        qk_printf("wget: socket: %s\n", qk_strerror(sock));
        return 1;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = QK_AF_INET;
    addr.sin_port = qk_htons((unsigned short)port);
    addr.sin_addr = qk_htonl(ip);
    {
        long cr = qk_syscall3(QK_SYS_connect, sock, (long)&addr, sizeof(addr));
        if (cr != 0) {
            qk_printf("wget: connect to port %d: %s\n", port, qk_strerror(cr));
            qk_close(sock);
            return 1;
        }
    }

    /* Build the HTTP/1.0 request (Host carries the name or address as given). */
    memcpy(req + req_len, "GET ", 4);
    req_len += 4;
    for (const char *q = path; *q && req_len < (int)sizeof(req) - 128; q++)
        req[req_len++] = *q;
    memcpy(req + req_len, " HTTP/1.0\r\nHost: ", 17);
    req_len += 17;
    for (const char *q = host_start; *q && *q != ':' && *q != '/'; q++)
        req[req_len++] = *q;
    if (port != 80) {
        req[req_len++] = ':';
        put_uint(req, &req_len, (unsigned int)port);
    }
    {
        static const char tail[] =
            "\r\nUser-Agent: qiming-wget/0.1\r\nConnection: close\r\n\r\n";
        memcpy(req + req_len, tail, sizeof(tail) - 1);
        req_len += (int)(sizeof(tail) - 1);
    }

    if (write_all(sock, req, (unsigned long)req_len) != 0) {
        qk_eputs("wget: failed to send the request\n");
        qk_close(sock);
        return 1;
    }

    /* Read the response header (up to the blank line). */
    while (hdr_end < 0 && hdr_len < (int)sizeof(hdr)) {
        long r = qk_read(sock, hdr + hdr_len, (unsigned long)(sizeof(hdr) - hdr_len));
        if (r < 0) {
            qk_printf("wget: read: %s\n", qk_strerror(r));
            qk_close(sock);
            return 1;
        }
        if (r == 0)
            break;
        hdr_len += (int)r;
        for (int i = 0; i + 4 <= hdr_len; i++) {
            if (hdr[i] == '\r' && hdr[i + 1] == '\n' &&
                hdr[i + 2] == '\r' && hdr[i + 3] == '\n') {
                hdr_end = i + 4;
                break;
            }
        }
    }
    if (hdr_end < 0) {
        qk_eputs("wget: incomplete HTTP response header\n");
        qk_close(sock);
        return 1;
    }

    /* First line: "HTTP/x.y CODE reason".  Accept 200 only. */
    {
        int i = 0;
        while (i < hdr_end && hdr[i] != ' ')
            i++;
        if (i < hdr_end)
            i++;
        while (i < hdr_end && hdr[i] == ' ')
            i++;
        for (int k = 0; k < 3 && i < hdr_end; k++, i++) {
            if (hdr[i] < '0' || hdr[i] > '9') {
                status = -1;
                break;
            }
            status = status * 10 + (hdr[i] - '0');
        }
    }
    /* Print the status line (up to CRLF) for the log. */
    {
        int line_end = 0;
        while (line_end < hdr_end && !(hdr[line_end] == '\r' &&
                                       line_end + 1 < hdr_end && hdr[line_end + 1] == '\n'))
            line_end++;
        qk_puts("wget: ");
        qk_putn(1, hdr, (unsigned long)line_end);
        qk_puts("\n");
    }
    if (status != 200) {
        qk_printf("wget: server returned status %d\n", status);
        qk_close(sock);
        return 1;
    }

    if (out_path) {
        out_fd = qk_open(out_path, QK_O_WRONLY | QK_O_CREAT | QK_O_TRUNC);
        if (out_fd < 0) {
            qk_printf("wget: %s: %s\n", out_path, qk_strerror(out_fd));
            qk_close(sock);
            return 1;
        }
    }

    if (hdr_end < hdr_len) {
        unsigned long n = (unsigned long)(hdr_len - hdr_end);
        if (write_all(out_fd, hdr + hdr_end, n) != 0) {
            qk_eputs("wget: write failed\n");
            if (out_path)
                qk_close(out_fd);
            qk_close(sock);
            return 1;
        }
        total += (long)n;
    }

    for (;;) {
        char buf[512];
        long r = qk_read(sock, buf, sizeof(buf));
        if (r < 0) {
            qk_printf("wget: read: %s\n", qk_strerror(r));
            if (out_path)
                qk_close(out_fd);
            qk_close(sock);
            return 1;
        }
        if (r == 0)
            break;
        if (write_all(out_fd, buf, (unsigned long)r) != 0) {
            qk_eputs("wget: write failed\n");
            if (out_path)
                qk_close(out_fd);
            qk_close(sock);
            return 1;
        }
        total += r;
    }

    qk_close(sock);
    if (out_path) {
        qk_close(out_fd);
        qk_printf("wget: saved %ld bytes to %s\n", total, out_path);
    } else {
        qk_printf("wget: %ld bytes\n", total);
    }
    return 0;
}
