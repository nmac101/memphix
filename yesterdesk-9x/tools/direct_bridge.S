// SPDX-License-Identifier: GPL-2.0-or-later
#include "direct_bridge.h"
// Processors before Ivy Bridge (2012) lack the FSGSBASE instructions, and only
// the kernel sets the FS base there (arch_prctl). It clears the FS selector,
// so a selector of the guest is loaded alone: that brings its base. The host
// has no GS base. Clobbers RAX, RCX, R9, R10 and R11.
.macro ARCH_PRCTL code
    movq %rdi,%r9
    movq %rsi,%r10
    movq %rax,%rsi
    movl $\code,%edi
    movl $158,%eax
    syscall
    movq %r9,%rdi
    movq %r10,%rsi
.endm
.text
.p2align 4
.global neo98_direct_enter
.type neo98_direct_enter,@function
neo98_direct_enter:
    movq %rsp,DIRECT_HOST_SP(%rdi)
    movq %rbx,DIRECT_HOST_RBX(%rdi)
    movq %rbp,DIRECT_HOST_RBP(%rdi)
    movq %r12,DIRECT_HOST_R12(%rdi)
    movq %r13,DIRECT_HOST_R13(%rdi)
    movq %r14,DIRECT_HOST_R14(%rdi)
    movq %r15,DIRECT_HOST_R15(%rdi)
    cmpb $0,neo98_direct_fsgsbase(%rip)
    je 1f
    rdfsbase %rax
    movq %rax,DIRECT_HOST_FS(%rdi)
    rdgsbase %rax
    movq %rax,DIRECT_HOST_GS(%rdi)
    jmp 2f
1:
    movq %fs:0,%rax // the thread block starts with its own address
    movq %rax,DIRECT_HOST_FS(%rdi)
    movq $0,DIRECT_HOST_GS(%rdi)
2:
    movw %ds,DIRECT_HOST_DS(%rdi)
    movw %es,DIRECT_HOST_ES(%rdi)
    movw %fs,DIRECT_HOST_FSS(%rdi)
    movw %gs,DIRECT_HOST_GSS(%rdi)
    movw %ss,DIRECT_HOST_SS(%rdi)
    pushfq
    popq DIRECT_HOST_FLAGS(%rdi)
    fxsave64 DIRECT_HOST_FP(%rdi)
    movq %rdi,%r12
    movq %rdi,neo98_direct_active_frame(%rip)
    pushq 96(%r12)
    pushq 32(%r12)
    pushq 72(%r12)
    pushq 88(%r12)
    pushq 64(%r12)
    movw 80(%r12),%ax
    movw %ax,%es
    movw 104(%r12),%ax
    movw %ax,%ds
    movw 112(%r12),%ax
    movw %ax,%fs
    movw 120(%r12),%ax
    movw %ax,%gs
    fxrstor64 DIRECT_GUEST_FP(%r12)
    movl 0(%r12),%eax
    movl 8(%r12),%ecx
    movl 16(%r12),%edx
    movl 24(%r12),%ebx
    movl 40(%r12),%ebp
    movl 48(%r12),%esi
    movl 56(%r12),%edi
    iretq
.global neo98_direct_enter_end
neo98_direct_enter_end:
.size neo98_direct_enter,.-neo98_direct_enter

// This position-independent fragment is copied below 4 GiB. R12 survives
// compatibility-mode execution and points at this Run's host frame.
.p2align 4
.global neo98_direct_gate_start
neo98_direct_gate_start:
    // The far call of 32-bit code (9Ah ptr16:32): it pushed EIP and CS.
    movq $1,DIRECT_EVENT(%r12)
    jmp 1f
    // The far jump of 16-bit code (66h EAh ptr16:32) to the stub of its
    // gate slot, which put the number of the slot into R11; it pushed nothing.
.global neo98_direct_gate16_entry
neo98_direct_gate16_entry:
    movq $4,DIRECT_EVENT(%r12)
    movq %r11,DIRECT_EVENT+24(%r12)
1:
    movl %eax,0(%r12)
    movl %ecx,8(%r12)
    movl %edx,16(%r12)
    movl %ebx,24(%r12)
    movl %esp,32(%r12)
    movl %ebp,40(%r12)
    movl %esi,48(%r12)
    movl %edi,56(%r12)
    movq DIRECT_HOST_SP(%r12),%rsp
    pushfq
    popq 72(%r12)
    movw %es,80(%r12)
    movw %ss,96(%r12)
    movw %ds,104(%r12)
    movw %fs,112(%r12)
    movw %gs,120(%r12)
    fxsave64 DIRECT_GUEST_FP(%r12)
    // The absolute address is patched in the copied fragment.
    .byte 0x48,0xb8
    .quad 0
    jmp *%rax
.global neo98_direct_gate_end
neo98_direct_gate_end:

.global neo98_direct_finish
.type neo98_direct_finish,@function
neo98_direct_finish:
    pushq DIRECT_HOST_FLAGS(%r12)
    popfq
    movw DIRECT_HOST_DS(%r12),%ax
    movw %ax,%ds
    movw DIRECT_HOST_ES(%r12),%ax
    movw %ax,%es
    movw DIRECT_HOST_FSS(%r12),%ax
    movw %ax,%fs
    movw DIRECT_HOST_GSS(%r12),%ax
    movw %ax,%gs
    movw DIRECT_HOST_SS(%r12),%ax
    movw %ax,%ss
    movq DIRECT_HOST_FS(%r12),%rax
    cmpb $0,neo98_direct_fsgsbase(%rip)
    je 1f
    wrfsbase %rax
    movq DIRECT_HOST_GS(%r12),%rax
    wrgsbase %rax
    jmp 2f
1:
    ARCH_PRCTL 0x1002 // ARCH_SET_FS
2:
    fxrstor64 DIRECT_HOST_FP(%r12)
    movq DIRECT_HOST_SP(%r12),%rsp
    movq DIRECT_HOST_RBX(%r12),%rbx
    movq DIRECT_HOST_RBP(%r12),%rbp
    movq DIRECT_HOST_R13(%r12),%r13
    movq DIRECT_HOST_R14(%r12),%r14
    movq DIRECT_HOST_R15(%r12),%r15
    movq DIRECT_HOST_R12(%r12),%r12
    movq $0,neo98_direct_active_frame(%rip)
    ret
.size neo98_direct_finish,.-neo98_direct_finish

// A kernel signal starts in 64-bit mode with the guest's FS/GS bases.
// Restore host TLS before entering C, including when a transition was
// interrupted. Signals on other host threads keep those threads' TLS.
.p2align 4
.global neo98_direct_signal
.type neo98_direct_signal,@function
.weak neo98_direct_handle_signal
neo98_direct_signal:
    subq $56,%rsp
    cmpb $0,neo98_direct_fsgsbase(%rip)
    je 1f
    rdfsbase %rax
    movq %rax,0(%rsp)
    rdgsbase %rax
    movq %rax,8(%rsp)
    jmp 2f
1:
    movq %rsp,%rax
    ARCH_PRCTL 0x1003 // ARCH_GET_FS
2:
    movw %ds,16(%rsp)
    movw %es,18(%rsp)
    movw %fs,20(%rsp)
    movw %gs,22(%rsp)
    movw %ss,24(%rsp)
    movq neo98_direct_active_frame(%rip),%r8
    testq %r8,%r8
    jz .Lsignal_no_frame
    movl $186,%eax
    syscall
    cmpq neo98_direct_active_tid(%rip),%rax
    jne .Lsignal_no_frame
    cmpw $0x33,184(%rdx)
    je .Lsignal_host_segments
    movw 16(%rsp),%ax
    movw %ax,104(%r8)
    movw 18(%rsp),%ax
    movw %ax,80(%r8)
    movw 20(%rsp),%ax
    movw %ax,112(%r8)
    movw 22(%rsp),%ax
    movw %ax,120(%r8)
.Lsignal_host_segments:
    pushq DIRECT_HOST_FLAGS(%r8)
    popfq
    movw DIRECT_HOST_DS(%r8),%ax
    movw %ax,%ds
    movw DIRECT_HOST_ES(%r8),%ax
    movw %ax,%es
    movw DIRECT_HOST_FSS(%r8),%ax
    movw %ax,%fs
    movw DIRECT_HOST_GSS(%r8),%ax
    movw %ax,%gs
    movw DIRECT_HOST_SS(%r8),%ax
    movw %ax,%ss
    movq DIRECT_HOST_FS(%r8),%rax
    cmpb $0,neo98_direct_fsgsbase(%rip)
    je 1f
    wrfsbase %rax
    movq DIRECT_HOST_GS(%r8),%rax
    wrgsbase %rax
    jmp 2f
1:
    ARCH_PRCTL 0x1002
2:
    fxrstor64 DIRECT_HOST_FP(%r8)
    movq %r8,%rcx
    jmp .Lsignal_c
.Lsignal_no_frame:
    xorq %rcx,%rcx
.Lsignal_c:
    cld
    call neo98_direct_handle_signal@PLT
    testl %eax,%eax
    jnz .Lsignal_done
    movw 16(%rsp),%ax
    movw %ax,%ds
    movw 18(%rsp),%ax
    movw %ax,%es
    movw 20(%rsp),%ax
    movw %ax,%fs
    movw 22(%rsp),%ax
    movw %ax,%gs
    movw 24(%rsp),%ax
    movw %ax,%ss
    movq 0(%rsp),%rax
    cmpb $0,neo98_direct_fsgsbase(%rip)
    je 1f
    wrfsbase %rax
    movq 8(%rsp),%rax
    wrgsbase %rax
    jmp .Lsignal_done
1:
    cmpw $0,20(%rsp)
    jne .Lsignal_done
    ARCH_PRCTL 0x1002
.Lsignal_done:
    addq $56,%rsp
    ret
.size neo98_direct_signal,.-neo98_direct_signal
.bss
.p2align 3
.global neo98_direct_active_frame
neo98_direct_active_frame:
    .quad 0
.global neo98_direct_active_tid
neo98_direct_active_tid:
    .quad 0
.data
.global neo98_direct_fsgsbase
neo98_direct_fsgsbase:
    .byte 1
.section .note.GNU-stack,"",@progbits
