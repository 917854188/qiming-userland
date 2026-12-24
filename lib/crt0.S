/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Program entry point.  The kernel enters a new process at _start with RSP
 * pointing at a 16-byte-aligned frame: [argc][argv 0..argc-1][NULL][envp NULL].
 * crt0 reads argc/argv and calls main(argc, argv); the return value becomes
 * the exit status passed to exit().
 */
    .text
    .global _start
    .type _start, @function
_start:
    xorl %ebp, %ebp
    movq %rsp, %rdx          /* initial stack frame */
    movl (%rdx), %edi        /* argc */
    leaq 8(%rdx), %rsi       /* argv */
    call main
    movl %eax, %edi          /* exit status */
    movl $10, %eax           /* QK_SYS_exit */
    syscall
1:  jmp 1b
    .size _start, .-_start

    .section .note.GNU-stack,"",@progbits
