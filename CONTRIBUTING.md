# Contributing to qiming-userland

Thanks for your interest! This repository holds the user-space side of
QimingOS: the shell and utilities, the tiny freestanding C library and the
system-call wrappers. The kernel lives in
[917854188/qiming-os](https://github.com/917854188/qiming-os).

## Ground rules

* License: GPL-2.0-only. By contributing you agree your work is licensed
  under those terms.
* Sign off every commit (`git commit -s`), certifying the
  [Developer Certificate of Origin](DCO).
* Keep the build warning-free with the pinned flags in the `Makefile`
  (baseline x86-64, no SSE/AVX, no red zone, no PIE, freestanding).
* Programs must not depend on a host libc. Use `include/qk.h`; if a new
  wrapper is needed add it to `lib/syscall.c` and `include/qk.h`.
* ABI changes: `include/qiming/syscall.h` is a copy of
  `qiming-os/include/uapi/qiming/syscall.h`. Change the kernel header first,
  then update the copy here in the same change set.
* New commands belong in `programs/` and must be added to `PROGS` in the
  `Makefile` plus the kernel Makefile's `USERLAND_PROGS` list when they
  should ship in the initrd.

## Building and testing

```sh
make                 # builds build/{sh,echo,cat,ls}.elf
```

End-to-end testing happens in the QimingOS tree:

```sh
make -C ../qiming-os USERLAND_DIR="$PWD"
cd ../qiming-os && make run
```

and the kernel's `scripts/test.py` exercises `run /bin/ls`, `run /bin/cat`,
`run /bin/sh -c ...` and an interactive `run /bin/sh` session against the
initrd when the binaries are present.

## Reporting issues

Open an issue in this repository (for the userland or ABI wrappers) or in
`qiming-os` (for kernel behaviour). Include the exact commands you ran,
the QEMU version and the serial output.
