/*
  eau_abi.S — ARM EABI integer-division runtime hooks in assembly.

  These four entry points are LTO-sensitive when written in C: with -flto the
  `__aeabi_*` symbols produced "undefined reference / unsupported relocation"
  against LTO partitions (GCC treats them as special runtime symbols).  Plain
  assembler objects are never LTO-ified, so the hooks resolve in both normal
  and -flto builds.  All computation lives in the C helpers in wiring_eau.cpp
  (EAU hardware divider, same semantics as libgcc).

  divmod stubs follow the ARM EABI calling convention: quotient in r0,
  remainder in r1.  Layout: push {r3,lr} keeps the stack 8-byte aligned.
*/

    .syntax unified
    .thumb
    .text

    .global __aeabi_uidiv
    .thumb_func
__aeabi_uidiv:
    push    {r3, lr}                /* 8-byte stack alignment */
    bl      eau_udiv                /* bl = wide range (short b on M0+ is
                                       Thumb-1 JUMP11, only ±2 KB) */
    pop     {r3, pc}

    .global __aeabi_idiv
    .thumb_func
__aeabi_idiv:
    push    {r3, lr}
    bl      eau_idiv
    pop     {r3, pc}

    .global __aeabi_uidivmod
    .thumb_func
__aeabi_uidivmod:
    push    {r3, lr}
    sub     sp, #8
    mov     r2, sp                  /* &quot */
    add     r3, sp, #4              /* &rem  */
    bl      eau_udivmod
    ldr     r0, [sp]                /* quot -> r0 */
    ldr     r1, [sp, #4]            /* rem  -> r1 */
    add     sp, #8
    pop     {r3, pc}

    .global __aeabi_idivmod
    .thumb_func
__aeabi_idivmod:
    push    {r3, lr}
    sub     sp, #8
    mov     r2, sp
    add     r3, sp, #4
    bl      eau_sdivmod
    ldr     r0, [sp]
    ldr     r1, [sp, #4]
    add     sp, #8
    pop     {r3, pc}
