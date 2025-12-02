section .data
num: dd 5
res: dd 0

section .text
global _start
_start:
    mov eax, [num]
    mov ecx, 1
ciclo:
    cmp eax, 1
    jle fin
    imul ecx, eax
    sub eax, 1
    jmp ciclo
fin:
    mov [res], ecx
    int 80