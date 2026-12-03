/* Cooperative context switch backends.
 *
 * sched_ctx_swap(from, to) saves the callee-saved registers on the current
 * stack, stores the stack pointer to *from and resumes at to.
 * sched_ctx_init(top, fn, udata) builds the first frame so that the task
 * starts in .Ltramp, which calls fn(udata) and then sched_task_exit().
 */

#if defined(__APPLE__)
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
#define SYM(x) CAT(_, x)
#else
#define SYM(x) x
#endif

/* ---------------------------------------------------------------- x86_64 */

#if defined(__x86_64__)

  .text
  .globl SYM(sched_ctx_swap)
SYM(sched_ctx_swap):
  pushq %rbp
  pushq %rbx
  pushq %r12
  pushq %r13
  pushq %r14
  pushq %r15
  movq  %rsp, (%rdi)
  movq  %rsi, %rsp
  popq  %r15
  popq  %r14
  popq  %r13
  popq  %r12
  popq  %rbx
  popq  %rbp
  ret

  .globl SYM(sched_ctx_init)
SYM(sched_ctx_init):
  andq  $-16, %rdi
  subq  $56, %rdi
  movq  %rsi, 24(%rdi)      /* r12 = entry */
  movq  %rdx, 16(%rdi)      /* r13 = udata */
  leaq  .Ltramp(%rip), %rax
  movq  %rax, 48(%rdi)      /* return address */
  movq  %rdi, %rax
  ret

.Ltramp:
  subq  $8, %rsp
  movq  %r13, %rdi
  callq *%r12
  callq SYM(sched_task_exit)
  ud2

/* ----------------------------------------------------------------- i386 */

#elif defined(__i386__)

  .text
  .globl SYM(sched_ctx_swap)
SYM(sched_ctx_swap):
  pushl %ebp
  pushl %ebx
  pushl %esi
  pushl %edi
  movl  20(%esp), %eax
  movl  24(%esp), %edx
  movl  %esp, (%eax)
  movl  %edx, %esp
  popl  %edi
  popl  %esi
  popl  %ebx
  popl  %ebp
  ret

  .globl SYM(sched_ctx_init)
SYM(sched_ctx_init):
  movl  4(%esp), %eax
  andl  $-16, %eax
  subl  $24, %eax
  movl  8(%esp), %edx
  movl  %edx, 0(%eax)       /* edi = entry */
  movl  12(%esp), %edx
  movl  %edx, 4(%eax)       /* esi = udata */
  movl  $0, 8(%eax)
  movl  $0, 12(%eax)
  call  1f
1:
  popl  %edx
  addl  $(.Ltramp - 1b), %edx
  movl  %edx, 16(%eax)      /* return address */
  ret

.Ltramp:
  subl  $8, %esp
  pushl %esi
  calll *%edi
  calll SYM(sched_task_exit)
  ud2

/* --------------------------------------------------------- armv6-m (m0+) */

#elif defined(__arm__) && defined(__ARM_ARCH_6M__)

  .syntax unified
  .thumb
  .text
  .globl SYM(sched_ctx_swap)
#if defined(__ELF__)
  .type SYM(sched_ctx_swap), %function
#endif
  .thumb_func
SYM(sched_ctx_swap):
  mov   r3, lr
  push  {r3}
  push  {r4-r7}
  mov   r3, r8
  mov   r4, r9
  mov   r5, r10
  mov   r6, r11
  push  {r3-r6}
  mov   r3, sp
  str   r3, [r0]
  mov   sp, r1
  pop   {r3-r6}
  mov   r8, r3
  mov   r9, r4
  mov   r10, r5
  mov   r11, r6
  pop   {r4-r7}
  pop   {r3}
  bx    r3

  .globl SYM(sched_ctx_init)
#if defined(__ELF__)
  .type SYM(sched_ctx_init), %function
#endif
  .thumb_func
SYM(sched_ctx_init):
  movs  r3, #7
  bics  r0, r3              /* top & ~7 */
  subs  r0, #36
  str   r1, [r0]            /* r8 = entry */
  str   r2, [r0, #4]        /* r9 = udata */
  movs  r3, #0
  str   r3, [r0, #8]
  str   r3, [r0, #12]
  str   r3, [r0, #16]
  str   r3, [r0, #20]
  str   r3, [r0, #24]
  str   r3, [r0, #28]
  adr   r3, .Ltramp
  adds  r3, r3, #1          /* thumb bit */
  str   r3, [r0, #32]
  bx    lr

  .balign 4
  .thumb_func
.Ltramp:
  mov   r0, r9
  blx   r8
  bl    SYM(sched_task_exit)
  b     .

/* -------------------------------------------------------- arm (armv7+) */

#elif defined(__arm__)

  .syntax unified
#if defined(__thumb__)
  .thumb
#else
  .arm
#endif
  .text
  .globl SYM(sched_ctx_swap)
#if defined(__ELF__)
  .type SYM(sched_ctx_swap), %function
#endif
#if defined(__thumb__)
  .thumb_func
#endif
SYM(sched_ctx_swap):
  push  {r4-r11, lr}
  sub   sp, sp, #4
  mov   r2, sp
  str   r2, [r0]
  mov   sp, r1
  add   sp, sp, #4
  pop   {r4-r11, lr}
  bx    lr

  .globl SYM(sched_ctx_init)
#if defined(__ELF__)
  .type SYM(sched_ctx_init), %function
#endif
#if defined(__thumb__)
  .thumb_func
#endif
SYM(sched_ctx_init):
  bic   r0, r0, #7
  sub   r0, r0, #40
  mov   r3, #0
  str   r3, [r0, #0]
  str   r1, [r0, #4]        /* r4 = entry */
  str   r2, [r0, #8]        /* r5 = udata */
  str   r3, [r0, #12]
  str   r3, [r0, #16]
  str   r3, [r0, #20]
  str   r3, [r0, #24]
  str   r3, [r0, #28]
  str   r3, [r0, #32]
  adr   r3, .Ltramp
#if defined(__thumb__)
  orr   r3, r3, #1          /* thumb bit */
#endif
  str   r3, [r0, #36]
  bx    lr

  .balign 4
  .thumb_func
.Ltramp:
  mov   r0, r5
  blx   r4
  bl    SYM(sched_task_exit)
  udf   #0

/* --------------------------------------------------------------- arm64 */

#elif defined(__aarch64__)

  .text
  .globl SYM(sched_ctx_swap)
SYM(sched_ctx_swap):
  stp   x19, x20, [sp, #-160]!
  stp   x21, x22, [sp, #16]
  stp   x23, x24, [sp, #32]
  stp   x25, x26, [sp, #48]
  stp   x27, x28, [sp, #64]
  stp   x29, x30, [sp, #80]
  mov   x2, sp
  str   x2, [x0]
  mov   sp, x1
  ldp   x21, x22, [sp, #16]
  ldp   x23, x24, [sp, #32]
  ldp   x25, x26, [sp, #48]
  ldp   x27, x28, [sp, #64]
  ldp   x29, x30, [sp, #80]
  ldp   x19, x20, [sp], #160
  ret

  .globl SYM(sched_ctx_init)
SYM(sched_ctx_init):
  and   x0, x0, #-16
  sub   x0, x0, #160
  stp   x1, x2, [x0]        /* x19 = entry, x20 = udata */
  mov   x3, #0
  stp   x3, x3, [x0, #16]
  stp   x3, x3, [x0, #32]
  stp   x3, x3, [x0, #48]
  stp   x3, x3, [x0, #64]
  stp   x3, x3, [x0, #80]
  adr   x3, .Ltramp
  str   x3, [x0, #88]       /* x30 = trampoline */
  ret

.Ltramp:
  mov   x0, x20
  blr   x19
  bl    SYM(sched_task_exit)
  brk   #0

/* ------------------------------------------------------------- riscv64 */

#elif defined(__riscv) && (__riscv_xlen == 64)

  .text
  .globl SYM(sched_ctx_swap)
SYM(sched_ctx_swap):
  addi  sp, sp, -112
  sd    ra, 0(sp)
  sd    s0, 8(sp)
  sd    s1, 16(sp)
  sd    s2, 24(sp)
  sd    s3, 32(sp)
  sd    s4, 40(sp)
  sd    s5, 48(sp)
  sd    s6, 56(sp)
  sd    s7, 64(sp)
  sd    s8, 72(sp)
  sd    s9, 80(sp)
  sd    s10, 88(sp)
  sd    s11, 96(sp)
  mv    t0, sp
  sd    t0, 0(a0)
  mv    sp, a1
  ld    ra, 0(sp)
  ld    s0, 8(sp)
  ld    s1, 16(sp)
  ld    s2, 24(sp)
  ld    s3, 32(sp)
  ld    s4, 40(sp)
  ld    s5, 48(sp)
  ld    s6, 56(sp)
  ld    s7, 64(sp)
  ld    s8, 72(sp)
  ld    s9, 80(sp)
  ld    s10, 88(sp)
  ld    s11, 96(sp)
  addi  sp, sp, 112
  ret

  .globl SYM(sched_ctx_init)
SYM(sched_ctx_init):
  andi  a0, a0, -16
  addi  a0, a0, -112
  lla   t0, .Ltramp
  sd    t0, 0(a0)           /* ra = trampoline */
  sd    a1, 8(a0)           /* s0 = entry */
  sd    a2, 16(a0)          /* s1 = udata */
  sd    zero, 24(a0)
  sd    zero, 32(a0)
  sd    zero, 40(a0)
  sd    zero, 48(a0)
  sd    zero, 56(a0)
  sd    zero, 64(a0)
  sd    zero, 72(a0)
  sd    zero, 80(a0)
  sd    zero, 88(a0)
  sd    zero, 96(a0)
  ret

.Ltramp:
  mv    a0, s1
  jalr  s0
  call  SYM(sched_task_exit)
  unimp

/* ------------------------------------------------------------- riscv32 */

#elif defined(__riscv) && (__riscv_xlen == 32)

  .text
  .globl SYM(sched_ctx_swap)
SYM(sched_ctx_swap):
  addi  sp, sp, -64
  sw    ra, 0(sp)
  sw    s0, 4(sp)
  sw    s1, 8(sp)
  sw    s2, 12(sp)
  sw    s3, 16(sp)
  sw    s4, 20(sp)
  sw    s5, 24(sp)
  sw    s6, 28(sp)
  sw    s7, 32(sp)
  sw    s8, 36(sp)
  sw    s9, 40(sp)
  sw    s10, 44(sp)
  sw    s11, 48(sp)
  mv    t0, sp
  sw    t0, 0(a0)
  mv    sp, a1
  lw    ra, 0(sp)
  lw    s0, 4(sp)
  lw    s1, 8(sp)
  lw    s2, 12(sp)
  lw    s3, 16(sp)
  lw    s4, 20(sp)
  lw    s5, 24(sp)
  lw    s6, 28(sp)
  lw    s7, 32(sp)
  lw    s8, 36(sp)
  lw    s9, 40(sp)
  lw    s10, 44(sp)
  lw    s11, 48(sp)
  addi  sp, sp, 64
  ret

  .globl SYM(sched_ctx_init)
SYM(sched_ctx_init):
  andi  a0, a0, -16
  addi  a0, a0, -64
  lla   t0, .Ltramp
  sw    t0, 0(a0)           /* ra = trampoline */
  sw    a1, 4(a0)           /* s0 = entry */
  sw    a2, 8(a0)           /* s1 = udata */
  sw    zero, 12(a0)
  sw    zero, 16(a0)
  sw    zero, 20(a0)
  sw    zero, 24(a0)
  sw    zero, 28(a0)
  sw    zero, 32(a0)
  sw    zero, 36(a0)
  sw    zero, 40(a0)
  sw    zero, 44(a0)
  sw    zero, 48(a0)
  ret

.Ltramp:
  mv    a0, s1
  jalr  s0
  call  SYM(sched_task_exit)
  unimp

#else
#error "scheduler: no context backend for this architecture"
#endif
