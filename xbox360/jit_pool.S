    .section .jit,"awx",@nobits
    .balign 0x10000
    .globl kixsharp_jit_pool_start
kixsharp_jit_pool_start:
    .space 0x40000
    .globl kixsharp_jit_pool_end
kixsharp_jit_pool_end:
