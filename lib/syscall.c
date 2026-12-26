/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * System call entry and the thin wrappers used by every program.
 * The QimingOS ABI passes the number in RAX, arguments in RDI, RSI, RDX and
 * R10, and returns either a non-negative result or -errno in RAX.
 */
#include <qk.h>

long qk_syscall1(long nr, long a)
{
    long ret;

    __asm__ volatile("syscall"
                     : "=a"(ret)
                     : "a"(nr), "D"(a)
                     : "rcx", "r11", "memory");
    return ret;
}

long qk_syscall2(long nr, long a, long b)
{
    long ret;

    __asm__ volatile("syscall"
                     : "=a"(ret)
                     : "a"(nr), "D"(a), "S"(b)
                     : "rcx", "r11", "memory");
    return ret;
}

long qk_syscall3(long nr, long a, long b, long c)
{
    long ret;

    __asm__ volatile("syscall"
                     : "=a"(ret)
                     : "a"(nr), "D"(a), "S"(b), "d"(c)
                     : "rcx", "r11", "memory");
    return ret;
}

long qk_syscall4(long nr, long a, long b, long c, long d)
{
    long ret;
    register long r10 __asm__("r10") = d;

    __asm__ volatile("syscall"
                     : "=a"(ret)
                     : "a"(nr), "D"(a), "S"(b), "d"(c), "r"(r10)
                     : "rcx", "r11", "memory");
    return ret;
}

long qk_syscall6(long nr, long a, long b, long c, long d, long e, long f)
{
    long ret;
    register long r10 __asm__("r10") = d;
    register long r8 __asm__("r8") = e;
    register long r9 __asm__("r9") = f;

    __asm__ volatile("syscall"
                     : "=a"(ret)
                     : "a"(nr), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return ret;
}

long qk_read(int fd, void *buf, unsigned long len)
{
    return qk_syscall3(QK_SYS_read, fd, (long)buf, (long)len);
}

long qk_write(int fd, const void *buf, unsigned long len)
{
    return qk_syscall3(QK_SYS_write, fd, (long)buf, (long)len);
}

int qk_open(const char *path, int flags)
{
    return (int)qk_syscall3(QK_SYS_open, (long)path, flags, 0);
}

int qk_openat(int dirfd, const char *path, int flags)
{
    return (int)qk_syscall4(QK_SYS_openat, dirfd, (long)path, flags, 0);
}

int qk_close(int fd)
{
    return (int)qk_syscall1(QK_SYS_close, fd);
}

long qk_lseek(int fd, long off, int whence)
{
    return qk_syscall3(QK_SYS_lseek, fd, off, whence);
}

int qk_stat(const char *path, struct qk_stat *st)
{
    return (int)qk_syscall2(QK_SYS_stat, (long)path, (long)st);
}

int qk_fstat(int fd, struct qk_stat *st)
{
    return (int)qk_syscall2(QK_SYS_fstat, fd, (long)st);
}

long qk_getdents64(int fd, void *buf, unsigned long len)
{
    return qk_syscall3(QK_SYS_getdents64, fd, (long)buf, (long)len);
}

long qk_getcwd(char *buf, unsigned long size)
{
    return qk_syscall2(QK_SYS_getcwd, (long)buf, (long)size);
}

int qk_chdir(const char *path)
{
    return (int)qk_syscall1(QK_SYS_chdir, (long)path);
}

long qk_ioctl(int fd, unsigned long req, void *arg)
{
    return qk_syscall3(QK_SYS_ioctl, fd, (long)req, (long)arg);
}

int qk_mkdir(const char *path)
{
    return (int)qk_syscall1(QK_SYS_mkdir, (long)path);
}

int qk_unlink(const char *path)
{
    return (int)qk_syscall1(QK_SYS_unlink, (long)path);
}

long qk_fork(void)
{
    return qk_syscall1(QK_SYS_fork, 0);
}

int qk_execve(const char *path, char *const argv[], char *const envp[])
{
    return (int)qk_syscall3(QK_SYS_execve, (long)path, (long)argv, (long)envp);
}

int qk_pipe(int fds[2])
{
    return (int)qk_syscall1(QK_SYS_pipe, (long)fds);
}

int qk_dup2(int oldfd, int newfd)
{
    return (int)qk_syscall2(QK_SYS_dup2, oldfd, newfd);
}

long qk_wait4(long pid, int *status, int options)
{
    return qk_syscall4(QK_SYS_wait4, pid, (long)status, options, 0);
}

long qk_waitpid(long pid, int *status, int options)
{
    return qk_syscall3(QK_SYS_waitpid, pid, (long)status, options);
}

long qk_kill(long pid, int sig)
{
    return qk_syscall2(QK_SYS_kill, pid, sig);
}

long qk_sigaction(int sig, const struct qk_sigaction *act,
                  struct qk_sigaction *old)
{
    return qk_syscall3(QK_SYS_sigaction, sig, (long)act, (long)old);
}

long qk_sigreturn(void)
{
    return qk_syscall1(QK_SYS_sigreturn, 0);
}

long qk_gettimeofday(struct qk_timeval *tv)
{
    return qk_syscall2(QK_SYS_gettimeofday, (long)tv, 0);
}

int qk_fchdir(int fd)
{
    return (int)qk_syscall1(QK_SYS_fchdir, fd);
}

long qk_brk(unsigned long addr)
{
    return qk_syscall1(QK_SYS_brk, (long)addr);
}

long qk_mmap(void *addr, unsigned long len, int prot, int flags)
{
    return qk_syscall6(QK_SYS_mmap, (long)addr, (long)len, prot, flags, -1, 0);
}

long qk_munmap(void *addr, unsigned long len)
{
    return qk_syscall2(QK_SYS_munmap, (long)addr, (long)len);
}

int qk_rename(const char *oldpath, const char *newpath)
{
    return (int)qk_syscall2(QK_SYS_rename, (long)oldpath, (long)newpath);
}

int qk_uname(struct qk_utsname *buf)
{
    return (int)qk_syscall1(QK_SYS_uname, (long)buf);
}

long qk_getpid(void)
{
    return qk_syscall1(QK_SYS_getpid, 0);
}

long qk_nanosleep(long ms)
{
    struct qk_timespec ts;

    if (ms < 0)
        ms = 0;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    return qk_syscall2(QK_SYS_nanosleep, (long)&ts, 0);
}

long qk_sched_yield(void)
{
    return qk_syscall1(QK_SYS_sched_yield, 0);
}

void qk_exit(int status)
{
    qk_syscall1(QK_SYS_exit, status);
    for (;;)
        ;
}

int qk_socket(int domain, int type, int protocol)
{
    return (int)qk_syscall3(QK_SYS_socket, domain, type, protocol);
}

int qk_bind(int fd, const struct qk_sockaddr_in *addr)
{
    return (int)qk_syscall3(QK_SYS_bind, fd, (long)addr,
                            addr ? (long)sizeof(*addr) : 0);
}

int qk_connect(int fd, const struct qk_sockaddr_in *addr)
{
    return (int)qk_syscall3(QK_SYS_connect, fd, (long)addr,
                            addr ? (long)sizeof(*addr) : 0);
}

long qk_sendto(int fd, const void *buf, unsigned long len,
               const struct qk_sockaddr_in *addr)
{
    return qk_syscall6(QK_SYS_sendto, fd, (long)buf, (long)len, 0,
                       (long)addr, addr ? (long)sizeof(*addr) : 0);
}

long qk_recvfrom(int fd, void *buf, unsigned long len,
                 struct qk_sockaddr_in *addr)
{
    return qk_syscall6(QK_SYS_recvfrom, fd, (long)buf, (long)len, 0,
                       (long)addr, addr ? (long)sizeof(*addr) : 0);
}

int qk_gethostbyname(const char *name, unsigned int *addr)
{
    return (int)qk_syscall2(QK_SYS_gethostbyname, (long)name, (long)addr);
}

int qk_listen(int fd, int backlog)
{
    return (int)qk_syscall2(QK_SYS_listen, fd, backlog);
}

int qk_accept(int fd, struct qk_sockaddr_in *addr)
{
    return (int)qk_syscall3(QK_SYS_accept, fd, (long)addr,
                            addr ? (long)sizeof(*addr) : 0);
}

unsigned int qk_getuid(void)
{
    return (unsigned int)qk_syscall1(QK_SYS_getuid, 0);
}

unsigned int qk_getgid(void)
{
    return (unsigned int)qk_syscall1(QK_SYS_getgid, 0);
}

int qk_setuid(unsigned int uid)
{
    return (int)qk_syscall1(QK_SYS_setuid, (long)uid);
}

int qk_setgid(unsigned int gid)
{
    return (int)qk_syscall1(QK_SYS_setgid, (long)gid);
}

int qk_chmod(const char *path, unsigned int mode)
{
    return (int)qk_syscall2(QK_SYS_chmod, (long)path, (long)mode);
}

int qk_chown(const char *path, unsigned int uid, unsigned int gid)
{
    return (int)qk_syscall3(QK_SYS_chown, (long)path, (long)uid, (long)gid);
}
