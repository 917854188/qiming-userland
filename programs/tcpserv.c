/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * tcpserv: a one-connection TCP echo server (M5 slice 5.3).
 *
 *   tcpserv PORT
 *
 * Binds 0.0.0.0:PORT, listens with a backlog of one connection and accepts
 * the first client.  Every byte received is echoed back until the client
 * closes the connection, then the program prints a summary and exits 0.
 * This exercise of the kernel's listen()/accept() path is mainly used by
 * the QEMU test suite through a host port forward.
 */
#include <qk.h>

static void print_str(const char *s)
{
    unsigned long n = 0;
    while (s[n])
        n++;
    if (n)
        qk_write(1, s, n);
}

static void print_u32(unsigned int v)
{
    char buf[12];
    int i = 0;
    if (v == 0) {
        qk_write(1, "0", 1);
        return;
    }
    while (v > 0 && i < 10) {
        buf[i++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (i > 0)
        qk_write(1, &buf[--i], 1);
}

static void print_ip(unsigned int ip)
{
    print_u32((ip >> 24) & 0xff);
    print_str(".");
    print_u32((ip >> 16) & 0xff);
    print_str(".");
    print_u32((ip >> 8) & 0xff);
    print_str(".");
    print_u32(ip & 0xff);
}

static int parse_port(const char *s)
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
    if (!digits || *s != '\0' || port == 0)
        return -1;
    return port;
}

int main(int argc, char **argv)
{
    int fd;
    int client;
    int port;
    struct qk_sockaddr_in addr;
    struct qk_sockaddr_in peer;
    unsigned long total = 0;
    char buf[512];

    if (argc != 2) {
        print_str("tcpserv: usage: tcpserv PORT\n");
        return 1;
    }
    port = parse_port(argv[1]);
    if (port < 0) {
        print_str("tcpserv: invalid port\n");
        return 1;
    }
    fd = qk_socket(QK_AF_INET, QK_SOCK_STREAM, 0);
    if (fd < 0) {
        print_str("tcpserv: socket: failed\n");
        return 1;
    }
    addr.sin_family = QK_AF_INET;
    addr.sin_port = qk_htons((unsigned short)port);
    addr.sin_addr = 0;
    if (qk_bind(fd, &addr) < 0) {
        print_str("tcpserv: bind: failed\n");
        qk_close(fd);
        return 1;
    }
    if (qk_listen(fd, 1) < 0) {
        print_str("tcpserv: listen: failed\n");
        qk_close(fd);
        return 1;
    }
    print_str("tcpserv: listening on port ");
    print_u32((unsigned int)port);
    print_str("\n");

    client = qk_accept(fd, &peer);
    if (client < 0) {
        print_str("tcpserv: accept: failed\n");
        qk_close(fd);
        return 1;
    }
    print_str("tcpserv: connection from ");
    print_ip(peer.sin_addr);
    print_str(":");
    print_u32((unsigned int)(((peer.sin_port & 0xff) << 8) |
                             ((peer.sin_port >> 8) & 0xff)));
    print_str("\n");

    for (;;) {
        long n = qk_read(client, buf, sizeof(buf));
        if (n == 0)
            break;
        if (n < 0) {
            print_str("tcpserv: read: failed\n");
            qk_close(client);
            qk_close(fd);
            return 1;
        }
        if (qk_write(client, buf, (unsigned long)n) != n) {
            print_str("tcpserv: write: failed\n");
            qk_close(client);
            qk_close(fd);
            return 1;
        }
        total += (unsigned long)n;
    }
    qk_close(client);
    qk_close(fd);
    print_str("tcpserv: connection closed (");
    print_u32((unsigned int)total);
    print_str(" bytes echoed)\n");
    return 0;
}
