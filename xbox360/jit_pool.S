    .section .jit,"awx",@nobits
    .balign 32
    .globl kixsharp_jit_pool_start
kixsharp_jit_pool_start:
    .space 65536
    .globl kixsharp_jit_pool_end
kixsharp_jit_pool_end:
