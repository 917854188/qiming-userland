/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Tiny console output helpers.  No buffering: each token becomes one write()
 * syscall, which keeps the code small and the output ordering obvious.
 */
#include <qk.h>

void qk_putn(int fd, const char *s, unsigned long n)
{
    while (n > 0) {
        long w = qk_write(fd, s, n);

        if (w <= 0)
            return;
        s += w;
        n -= (unsigned long)w;
    }
}

void qk_puts(const char *s)
{
    qk_putn(1, s, strlen(s));
}

void qk_eputs(const char *s)
{
    qk_putn(2, s, strlen(s));
}

static int put_padded(int fd, const char *s, int len, int width, char pad)
{
    int total = 0;

    for (int i = len; i < width; i++) {
        qk_putn(fd, &pad, 1);
        total++;
    }
    if (len > 0) {
        qk_putn(fd, s, (unsigned long)len);
        total += len;
    }
    return total;
}

static int fmt_unsigned(char *out, unsigned long v, unsigned base, int upper)
{
    static const char digits_lo[] = "0123456789abcdef";
    static const char digits_hi[] = "0123456789ABCDEF";
    const char *digits = upper ? digits_hi : digits_lo;
    char tmp[32];
    int n = 0;
    int len = 0;

    if (v == 0) {
        out[0] = '0';
        return 1;
    }
    while (v > 0) {
        tmp[n++] = digits[v % base];
        v /= base;
    }
    while (n > 0)
        out[len++] = tmp[--n];
    return len;
}

int qk_printf(const char *fmt, ...)
{
    __builtin_va_list ap;
    int total = 0;

    __builtin_va_start(ap, fmt);
    for (const char *p = fmt; *p; p++) {
        if (*p != '%') {
            qk_putn(1, p, 1);
            total++;
            continue;
        }
        p++;
        if (*p == '\0')
            break;

        int zero = 0;
        int width = 0;
        if (*p == '0') {
            zero = 1;
            p++;
        }
        while (*p >= '0' && *p <= '9') {
            width = width * 10 + (*p - '0');
            p++;
        }
        int is_long = 0;
        while (*p == 'l') {
            is_long = 1;
            p++;
        }

        char num[32];
        if (*p == '%' || *p == 'c') {
            char c = (*p == '%') ? '%' : (char)__builtin_va_arg(ap, int);
            qk_putn(1, &c, 1);
            total++;
        } else if (*p == 's') {
            const char *s = __builtin_va_arg(ap, const char *);
            if (!s)
                s = "(null)";
            int len = (int)strlen(s);
            total += put_padded(1, s, len, width, ' ');
        } else if (*p == 'd' || *p == 'i') {
            long v = is_long ? __builtin_va_arg(ap, long)
                             : (long)__builtin_va_arg(ap, int);
            int neg = v < 0;
            unsigned long mag = neg ? -(unsigned long)v : (unsigned long)v;
            int len = 0;
            if (neg)
                num[len++] = '-';
            len += fmt_unsigned(num + len, mag, 10, 0);
            total += put_padded(1, num, len, width, zero ? '0' : ' ');
        } else if (*p == 'u' || *p == 'x' || *p == 'X') {
            unsigned long v = is_long ? __builtin_va_arg(ap, unsigned long)
                                      : (unsigned long)__builtin_va_arg(ap, unsigned int);
            unsigned base = (*p == 'u') ? 10 : 16;
            int len = fmt_unsigned(num, v, base, *p == 'X');
            total += put_padded(1, num, len, width, zero ? '0' : ' ');
        } else {
            qk_putn(1, p, 1);
            total++;
        }
    }
    __builtin_va_end(ap);
    return total;
}

const char *qk_strerror(long err)
{
    switch (err) {
    case -QK_EPERM:        return "operation not permitted";
    case -QK_ENOENT:       return "no such file or directory";
    case -QK_ESRCH:        return "no such process";
    case -QK_EINTR:        return "interrupted system call";
    case -QK_EIO:          return "I/O error";
    case -QK_E2BIG:        return "argument list too long";
    case -QK_EBADF:        return "bad file descriptor";
    case -QK_EPIPE:        return "broken pipe";
    case -QK_ECHILD:       return "no child processes";
    case -QK_EAGAIN:       return "resource temporarily unavailable";
    case -QK_ENOMEM:       return "out of memory";
    case -QK_EACCES:       return "permission denied";
    case -QK_EFAULT:       return "bad address";
    case -QK_EEXIST:       return "file exists";
    case -QK_ENOTDIR:      return "not a directory";
    case -QK_EISDIR:       return "is a directory";
    case -QK_EINVAL:       return "invalid argument";
    case -QK_EMFILE:       return "too many open files";
    case -QK_ENOTTY:       return "not a typewriter";
    case -QK_ENOSPC:       return "no space left on device";
    case -QK_ESPIPE:       return "illegal seek";
    case -QK_EROFS:        return "read-only file system";
    case -QK_ERANGE:       return "result out of range";
    case -QK_ENAMETOOLONG: return "file name too long";
    case -QK_ENOSYS:       return "not implemented";
    case -QK_ENOTSOCK:     return "socket operation on non-socket";
    case -QK_EAFNOSUPPORT: return "address family not supported";
    case -QK_EADDRINUSE:   return "address already in use";
    case -QK_ENETUNREACH:  return "network is unreachable";
    case -QK_ECONNRESET:   return "connection reset by peer";
    case -QK_EISCONN:      return "transport endpoint is already connected";
    case -QK_ENOTCONN:     return "transport endpoint is not connected";
    case -QK_ETIMEDOUT:    return "connection timed out";
    case -QK_ECONNREFUSED: return "connection refused";
    case -QK_EHOSTUNREACH: return "no route to host";
    default:               return "error";
    }
}
