/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * qiming-userland: minimal C library and system call wrappers for QimingOS.
 * Everything here is freestanding: there is no libc, no dynamic loader and
 * no hidden state.  Programs are linked statically against user.ld.
 */
#ifndef QIMING_USER_QK_H
#define QIMING_USER_QK_H

#include <qiming/syscall.h>

#ifndef QK_SIZE_T_DEFINED
#define QK_SIZE_T_DEFINED
typedef unsigned long size_t;
#endif

/* Raw system call entry points: RAX = number, RDI/RSI/RDX/R10 = arguments.
 * Errors are returned as -errno (see <qiming/syscall.h>). */
long qk_syscall1(long nr, long a);
long qk_syscall2(long nr, long a, long b);
long qk_syscall3(long nr, long a, long b, long c);
long qk_syscall4(long nr, long a, long b, long c, long d);
long qk_syscall6(long nr, long a, long b, long c, long d, long e, long f);

/* Thin wrappers around the implemented subset of the QimingOS ABI. */
long qk_read(int fd, void *buf, unsigned long len);
long qk_write(int fd, const void *buf, unsigned long len);
int qk_open(const char *path, int flags);
int qk_openat(int dirfd, const char *path, int flags);
int qk_close(int fd);
long qk_lseek(int fd, long off, int whence);
int qk_stat(const char *path, struct qk_stat *st);
int qk_fstat(int fd, struct qk_stat *st);
long qk_ioctl(int fd, unsigned long req, void *arg);
long qk_getdents64(int fd, void *buf, unsigned long len);
long qk_getcwd(char *buf, unsigned long size);
int qk_chdir(const char *path);
unsigned int qk_getuid(void);
unsigned int qk_getgid(void);
int qk_setuid(unsigned int uid);
int qk_setgid(unsigned int gid);
int qk_chmod(const char *path, unsigned int mode);
int qk_chown(const char *path, unsigned int uid, unsigned int gid);
int qk_mkdir(const char *path);
int qk_unlink(const char *path);
int qk_rename(const char *oldpath, const char *newpath);
int qk_uname(struct qk_utsname *buf);
long qk_fork(void);
int qk_execve(const char *path, char *const argv[], char *const envp[]);
int qk_pipe(int fds[2]);
int qk_socket(int domain, int type, int protocol);
int qk_bind(int fd, const struct qk_sockaddr_in *addr);
int qk_connect(int fd, const struct qk_sockaddr_in *addr);
long qk_sendto(int fd, const void *buf, unsigned long len,
               const struct qk_sockaddr_in *addr);
long qk_recvfrom(int fd, void *buf, unsigned long len,
                 struct qk_sockaddr_in *addr);
int qk_gethostbyname(const char *name, unsigned int *addr);
int qk_listen(int fd, int backlog);
int qk_accept(int fd, struct qk_sockaddr_in *addr);
static inline unsigned short qk_htons(unsigned short v)
{
    return (unsigned short)((v >> 8) | (v << 8));
}
static inline unsigned int qk_htonl(unsigned int v)
{
    return ((v & 0x000000ffu) << 24) | ((v & 0x0000ff00u) << 8) |
           ((v & 0x00ff0000u) >> 8) | ((v & 0xff000000u) >> 24);
}
int qk_dup2(int oldfd, int newfd);
long qk_wait4(long pid, int *status, int options);
long qk_waitpid(long pid, int *status, int options);
long qk_getpid(void);
long qk_kill(long pid, int sig);
long qk_sigaction(int sig, const struct qk_sigaction *act,
                  struct qk_sigaction *old);
long qk_sigreturn(void);
long qk_gettimeofday(struct qk_timeval *tv);
int qk_fchdir(int fd);
long qk_brk(unsigned long addr);
long qk_mmap(void *addr, unsigned long len, int prot, int flags);
long qk_munmap(void *addr, unsigned long len);
long qk_nanosleep(long ms);
long qk_sched_yield(void);
void qk_exit(int status) __attribute__((noreturn));

/* Minimal C library (defined in lib/string.c and lib/stdio.c). */
void *memcpy(void *dst, const void *src, unsigned long n);
void *memset(void *dst, int c, unsigned long n);
void *memmove(void *dst, const void *src, unsigned long n);
int memcmp(const void *a, const void *b, unsigned long n);
unsigned long strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, unsigned long n);
char *strcpy(char *dst, const char *src);
char *strchr(const char *s, int c);
long qk_atoi(const char *s);

void qk_putn(int fd, const char *s, unsigned long n);
void qk_puts(const char *s);
void qk_eputs(const char *s);
const char *qk_strerror(long err);
int qk_printf(const char *fmt, ...);

#endif /* QIMING_USER_QK_H */
