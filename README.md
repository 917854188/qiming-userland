# qiming-userland

User-space programs and a tiny freestanding C library for
[QimingOS](https://github.com/917854188/qiming-os), a from-scratch x86-64
operating system with its own kernel.

This repository is separate from the kernel so that ordinary programs
(`sh`, `echo`, `cat`, `ls`, `rm`, `mkdir`, `kill`, `cp`, `touch`, `head`,
`tail`, `wc`, `grep`, `sleep`, `qpm`, `mv`, `uname`, `wget`, `tcpserv`, `id`,
`chmod`, `chown`, `su`), the C library and the
system-call wrappers are
developed, reviewed and tested on their own, the way a Linux distribution
keeps its userland apart from the kernel.

* License: GPL-2.0-only (see [LICENSE](LICENSE))
* Kernel repository: <https://github.com/917854188/qiming-os>
* System call ABI: [qiming-os docs/syscall-abi.md](https://github.com/917854188/qiming-os/blob/main/docs/syscall-abi.md)

## What is here

```
include/qiming/syscall.h   UAPI copy: syscall numbers, errno values, structures
include/qk.h               the small library API used by programs
lib/crt0.S                 _start: read argc/argv from the initial stack, call main
lib/syscall.c              SYSCALL entry and thin wrappers (read/write/open/...)
lib/string.c               memcpy/memset/strlen/strcmp/... and qk_atoi
lib/stdio.c                qk_puts/qk_printf/qk_strerror
programs/sh.c              shell: interactive, -c, quoting, ';', pipes '|',
                           redirections '<' '>' '>>', '&' background jobs,
                           jobs/fg/bg builtins, fork/execve
programs/echo.c            echo [-n] WORDS
programs/cat.c             cat [FILE...]
programs/ls.c              ls [-a] [-l] [PATH...] (-l prints mode/uid/gid/size)
programs/rm.c              rm FILE... (unlink syscall)
programs/mkdir.c           mkdir DIR... (mkdir syscall, ramfs)
programs/kill.c            kill [-SIGNAL] PID... (kill syscall; CONT/STOP/TSTP)
programs/cp.c              cp SOURCE DEST (copy a file through a 512-byte buffer)
programs/touch.c           touch FILE... (create empty files)
programs/head.c            head [-n N | -c N] [FILE...] (first lines/bytes, stdin default)
programs/tail.c            tail [-n COUNT] [FILE...] (last lines, stdin default)
programs/wc.c              wc [-lwc] [FILE...] (line/word/byte counts, totals)
programs/grep.c            grep [-vn] PATTERN [FILE...] (exit 0/1/2)
programs/sleep.c           sleep SECONDS... (qk_nanosleep)
programs/qpm.c             qpm [-r REPO] list|info|install|remove (package manager)
programs/mv.c              mv SOURCE DEST (rename, copy+unlink across filesystems)
programs/uname.c           uname [-asnrvm] (kernel identification)
programs/wget.c            wget URL [OUT] (HTTP/1.0 GET client)
programs/tcpserv.c         tcpserv PORT (one-connection TCP echo server)
programs/id.c              id (prints uid=NAME(uid) gid=NAME(gid))
programs/chmod.c           chmod MODE FILE... (octal permission bits)
programs/chown.c           chown UID[:GID] FILE... (root only)
programs/su.c              su [--print-ids] [USER [CMD...]] (setuid-root)
user.ld                    link script: static non-PIE at 0x400000, RX + RW segments
```

There is no libc and no dynamic loader: every program is a static ELF64
`ET_EXEC` linked at `0x400000` and linked against the small library in this
tree. The kernel loads the image, builds the initial stack frame
(`[argc][argv...][NULL][envp NULL]`) and enters `_start` in ring 3.

## Building

```sh
make                 # gcc + ld + binutils
ls build/*.elf       # build/sh.elf ... build/wget.elf build/tcpserv.elf build/id.elf build/chmod.elf build/chown.elf build/su.elf (23 programs)
```

The compiler flags pin the baseline x86-64 ISA (no SSE/AVX, no red zone, no
PIE) so the programs run on the kernel's minimal CPU configuration.

## Running on QimingOS

The QimingOS Makefile can pull these binaries into its initrd. Build the
kernel with `USERLAND_DIR` pointing at this repository (it defaults to
`../qiming-userland`, so a sibling checkout works with no extra flags):

```sh
cd ../qiming-os
make USERLAND_DIR=../qiming-userland
make run             # QEMU
```

The initrd then contains `/bin/sh`, `/bin/echo`, `/bin/cat`, `/bin/ls`,
`/bin/rm`, `/bin/mkdir`, `/bin/kill`, `/bin/cp`, `/bin/touch`, `/bin/head`,
`/bin/tail`, `/bin/wc`, `/bin/grep`, `/bin/sleep`, `/bin/qpm`, `/bin/mv`,
`/bin/uname`, `/bin/wget`, `/bin/tcpserv`, `/bin/id`, `/bin/chmod`,
`/bin/chown` and `/bin/su` next to `/sbin/init`, `/bin/hello`, `/bin/sigtest`,
`/bin/heaptest`, `/bin/devtest`, `/bin/sighandler`, `/bin/jobtest`,
`/bin/socktest`, `/bin/permtest`, `/etc/hosts`, `/etc/motd`, `/etc/passwd`,
the example kernel module `/lib/modules/hello.ko` and the `/repo` demo
repository (`/repo/index.json`, `/repo/pool/hello/hello-1.0.0-x86_64.qpk`; 38
files). In the QimingOS shell:

```
qiming> run /bin/ls /bin
qiming> run /bin/cat /etc/motd
qiming> run /bin/sh -c "echo hello from sh; ls /bin"
qiming> run /bin/sh -c "echo piped | cat"
qiming> run /bin/sh -c "echo saved > /note.txt; cat /note.txt"
qiming> run /bin/sh -c "echo on disk > /disk/note.txt; cat /disk/note.txt"
qiming> run /bin/rm /disk/note.txt
qiming> run /bin/mkdir /tmpdir
qiming> run /bin/kill 9999
kill: 9999: no such process
qiming> run /bin/cp /etc/motd /copy.txt
qiming> run /bin/touch /empty.txt
qiming> run /bin/head -n 2 /copy.txt
qiming> run /bin/tail -n 1 /etc/motd
qiming> run /bin/mv /copy.txt /moved.txt
qiming> run /bin/uname -a
qiming> run /bin/head -c 16 /dev/zero | wc -c
qiming> run /bin/wc -l /copy.txt
qiming> run /bin/grep hello /etc/motd
qiming> run /bin/sleep 1
qiming> run /bin/qpm list
qpm: no packages installed
qiming> run /bin/qpm install hello
qpm: fetching hello 1.0.0 (x86_64)
qpm: installed hello 1.0.0 (2 files, 5083 bytes)
qiming> run /usr/bin/qhello
hello: from execve, argc=1
qiming> run /bin/qpm remove hello
qpm: removed hello 1.0.0
qiming> run /bin/heaptest
heaptest: 11 passed, 0 failed
qiming> run /bin/sh
$ echo interactive
$ ls -l /etc
$ echo appended >> /note.txt; cat < /note.txt
$ cat
^Z
[1] Stopped cat
$ jobs
[1] Stopped cat
$ fg %1
[1] cat
hello
^C
sh: killed by signal 2
$ exit
qiming>
```

`sh` supports `;` command sequences, single/double quoting and backslash
escapes, pipelines of up to four stages (`a | b | c`), input redirection `<`,
output redirection `>` (truncate) and `>>` (append), and comments starting
with `#`.  Builtins (`exit`, `cd`, `pwd`, `echo`, `jobs`, `fg`, `bg`,
`help`) run in the shell
itself when the command has no pipes or redirections, so `cd` and `exit`
affect the shell; every external program is forked and `execve`d (bare names
are looked up in `/bin`).  The shell's exit status is the status of the last
(pipeline) stage.  Job control: a trailing `&` starts the command in the
background (`[N] PID`), `jobs` lists jobs (`Running`/`Stopped`/`Done`),
`bg %N` resumes a stopped job in the background and `fg %N` resumes it in
the foreground; Ctrl-Z (`^Z`) stops the foreground command and turns it into
a stopped job. The shell ignores `SIGINT` and `SIGTSTP` itself.

`wget` is a minimal HTTP/1.0 GET client:

```
qiming> run /bin/wget http://10.0.2.2:8000/hello.txt /dl.txt
wget: connecting to 10.0.2.2:8000
wget: HTTP/1.0 200 OK
wget: saved 21 bytes to /dl.txt
qiming> run /bin/cat /dl.txt
hello from the socket
```

It accepts `http://HOST[:PORT]/PATH` (default port 80) where `HOST` is an
IPv4 address or a name resolved with `qk_gethostbyname`, sends `GET` with a
`Host` header (the name or address as given), requires a `200` status, writes the body to `OUT` (creating
or truncating it) or prints it to stdout when no output path is given, and
exits 1 on connection, protocol or file errors.

`tcpserv` is a one-connection TCP echo server built on the socket server
calls (syscalls 40 `listen` and 41 `accept`):

```
qiming> run /bin/tcpserv 18080
tcpserv: listening on port 18080
```

It binds `0.0.0.0:PORT`, listens with a backlog of one connection, accepts
the first client (printing `tcpserv: connection from A.B.C.D:P`), echoes
every byte back until the client closes the connection, prints
`tcpserv: connection closed (N bytes echoed)` and exits 0.  It is meant to
be reached through a QEMU user-mode port forward
(`-netdev user,id=net0,hostfwd=tcp:127.0.0.1:HOSTPORT-:18080 -device
e1000,netdev=net0`), which is how `scripts/test.py` tests it.

`id`, `chmod`, `chown` and `su` expose the multi-user permission syscalls
(42..47):

```
qiming> run /bin/id
uid=0(root) gid=0(root)
qiming> run /bin/sh -c "echo x > /uf.txt; chmod 600 /uf.txt; chown 1000:1000 /uf.txt; ls -l /uf.txt"
123 ... -rw------- 1000 1000        3  /uf.txt
qiming> run /bin/su user /bin/id
uid=1000(user) gid=1000(user)
qiming> run /bin/su user /bin/chmod 600 /etc/motd
chmod: /etc/motd: operation not permitted
qiming> run /bin/su user /bin/cat /etc/passwd
root:x:0:0:root:/root:/bin/sh
user:x:1000:1000:user:/home/user:/bin/sh
```

`chmod MODE FILE...` takes an octal mode (`600`, `0755`, ...; at most four
digits, including set-user-ID/set-group-ID/sticky). `chown UID[:GID] FILE...`
takes numeric ids (`-1` keeps a field) and is root-only. `su [USER [CMD...]]`
is a setuid-root program (mode 04755): it looks the user up in `/etc/passwd`
(`root` and `user` are packed in the initrd), calls `setgid` then `setuid`,
and executes `CMD` (default `/bin/sh`) with the remaining arguments; `su
--print-ids` only prints `su: uid=U gid=G` after switching. The permission
wrappers are `qk_getuid`, `qk_getgid`, `qk_setuid`, `qk_setgid`, `qk_chmod`
and `qk_chown`; `struct qk_stat` carries `st_uid` and `st_gid` next to
`st_mode`.

`qpm` is a small package manager prototype for the format in
[docs/package-format.md](https://github.com/917854188/qiming-os/blob/main/docs/package-format.md):
it reads a local directory repository (`/repo` by default, `-r REPO` to
change it), verifies the SHA-256 of the `.qpk` from `index.json` and the
`payload_sha256` from `meta.json`, checks every ustar header and rejects
unsafe member paths, installs files under `/usr`, and records packages in
`/var/lib/qpm/` (`installed`, `<name>.files`). Try the demo package `hello`
as shown above.

Without a `qiming-userland` checkout the kernel still builds; the initrd
simply ships only the built-in `init`, `hello`, `sigtest`, `heaptest`,
`devtest`, `sighandler`, `jobtest`, `socktest`, `permtest`, `hosts`, `motd`,
`passwd`, the example module and the `/repo` demo repository.

## System calls used

`read`, `write`, `open`, `close`, `stat`, `fstat`, `lseek`, `getcwd`,
`chdir`, `fchdir`, `getdents64`, `mkdir`, `unlink`, `rename`, `uname`,
`fork`, `execve`, `wait4`, `waitpid`, `kill`, `gettimeofday`, `pipe`,
`dup2`, `brk`, `mmap`, `munmap`, `ioctl`, `sigaction`, `sigreturn`, `exit`,
`getpid`, `nanosleep`, `sched_yield`, `socket`, `bind`, `connect`, `sendto`,
`recvfrom`, `listen`, `accept`, `gethostbyname`, `getuid`, `getgid`,
`setuid`, `setgid`, `chmod`, `chown`.
`qk_syscall6` passes all six argument registers (`RDI`, `RSI`, `RDX`, `R10`,
`R8`, `R9`); the `qk_brk`/`qk_mmap`/`qk_munmap` wrappers build on it, and
`mmap` accepts only anonymous private mappings (`fd=-1`, `offset=0`,
`QK_MAP_ANONYMOUS`, optional `QK_MAP_FIXED`).  `mkdir` creates directories in the
ramfs (`-EROFS` on the QFS1 `/disk`); `unlink` removes files on either
filesystem.  `rename` renames files on ramfs and QFS1 (an existing file is
replaced); `mv` falls back to copy + unlink when the move crosses
filesystems (`-EXDEV`).  `kill` queues a signal on a live process: a default action
terminates the target (wait status `128 + signal`), `SIGCHLD` is ignored,
and `qk_sigaction`/`qk_sigreturn` install and return from user handlers
(`SIG_DFL` 0, `SIG_IGN` 1 or a `void handler(int)`); Ctrl-C on the console
queues `SIGINT` on the reading process and interrupted reads return `-EINTR`
("interrupted system call").  Ctrl-Z queues `SIGTSTP` the same way (a
process can also be stopped with `SIGSTOP` and resumed with `SIGCONT`;
`wait4` accepts `QK_WNOHANG`/`QK_WUNTRACED`/`QK_WCONTINUED` and reports
exit, signal, stop and continue events).  `sh` ignores `SIGINT` and
`SIGTSTP` so only the foreground program is interrupted/stopped and the
interactive prompt reprompts on `-EINTR`; `cat` retries reads interrupted
with `-EINTR` after a `SIGCONT`.  `ioctl` supports
`TIOCGWINSZ` on the console and `/dev/tty` (returns 80x25 in
`struct qk_winsize`); other requests return `-ENOTTY`.  The userland header mirrors
`qiming-os/include/uapi/qiming/syscall.h`; keep the two in sync when the ABI
changes (the kernel repo is the source of truth).  The socket wrappers are
`qk_socket`, `qk_bind`, `qk_connect`, `qk_sendto`, `qk_recvfrom`,
`qk_listen` and `qk_accept` with
`qk_gethostbyname` resolving `/etc/hosts` and DNS names to a network-order
IPv4 address, and
`struct qk_sockaddr_in` (`qk_htons`/`qk_htonl` convert to network byte order);
only `QK_AF_INET` sockets are supported, UDP sockets and TCP streams (client
via `connect` and server via `listen`/`accept`), blocking reads, and
`QK_ENOTSOCK`/`QK_ECONNREFUSED`/`QK_ETIMEDOUT`/`QK_EADDRINUSE` are reported
through `qk_strerror`.

## Contributing

Contributions are welcome under the GPL-2.0-only license. Sign off every
commit (`git commit -s`, see [DCO](DCO)) and keep the build warning-free with
the pinned flags above.
