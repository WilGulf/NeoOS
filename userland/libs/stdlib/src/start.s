bits 64

extern c_start

section .text

global _start
_start:
    call c_start
    ret