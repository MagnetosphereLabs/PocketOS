.section .text.entry,"ax",@progbits
.global _start
_start:
    j tick
.balign 16
interrupt:
    ret
tick:
    la sp, __stack_top
    call pocket_tick
1:  j 1b
