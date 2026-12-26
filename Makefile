# SPDX-License-Identifier: GPL-2.0-only
# qiming-userland: freestanding user programs for QimingOS.
# Output: build/<program>.elf, ready to be shipped by qiming-os in its initrd.

CC ?= gcc
LD ?= ld
BUILD := build

CFLAGS := -std=gnu11 -ffreestanding -fno-pie -fno-pic -fno-builtin \
	-mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mno-80387 \
	-march=x86-64 -mno-avx -mno-avx2 \
	-fno-stack-protector -fno-asynchronous-unwind-tables \
	-Wall -Wextra -O2 -Iinclude
LDFLAGS := -nostdlib -static -s -z max-page-size=0x1000 --build-id=none -T user.ld

PROGS := sh echo cat ls rm mkdir kill cp touch head tail wc grep sleep qpm mv uname wget tcpserv id chmod chown su
LIB_SRCS := lib/syscall.c lib/string.c lib/stdio.c
LIB_OBJS := $(patsubst lib/%.c,$(BUILD)/lib/%.o,$(LIB_SRCS))
CRT0 := $(BUILD)/lib/crt0.o

all: $(addprefix $(BUILD)/,$(addsuffix .elf,$(PROGS)))

$(BUILD)/lib/crt0.o: lib/crt0.S
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/lib/%.o: lib/%.c include/qk.h include/qiming/syscall.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: programs/%.c include/qk.h include/qiming/syscall.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.elf: $(BUILD)/%.o $(CRT0) $(LIB_OBJS) user.ld
	$(LD) $(LDFLAGS) -o $@ $(CRT0) $< $(LIB_OBJS)

clean:
	rm -rf $(BUILD)

.PHONY: all clean
