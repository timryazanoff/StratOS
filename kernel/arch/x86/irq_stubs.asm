[BITS 32]

section .text

extern irq_handler

irq_common:
    pusha
    
    mov eax, [esp + 32] ; int_no
    
    push eax            ; arg 1: int_no
    
    call irq_handler
    
    add esp, 4          ; clean up argument
    popa
    add esp, 8          ; clean up int_no and dummy err_code
    iret

%macro IRQ 2
global irq_stub_%1
irq_stub_%1:
    push dword 0
    push dword %2
    jmp irq_common
%endmacro

IRQ 0,  32
IRQ 1,  33
IRQ 2,  34
IRQ 3,  35
IRQ 4,  36
IRQ 5,  37
IRQ 6,  38
IRQ 7,  39
IRQ 8,  40
IRQ 9,  41
IRQ 10, 42
IRQ 11, 43
IRQ 12, 44
IRQ 13, 45
IRQ 14, 46
IRQ 15, 47

global irq_stub_table
irq_stub_table:
%assign i 0
%rep 16
    dd irq_stub_%+i
%assign i i+1
%endrep