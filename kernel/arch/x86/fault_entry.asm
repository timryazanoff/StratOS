; 32 exception trampolines for the fault net.
; Uniform stack frame seen by fault_handler_c (pointer = pusha block):
;   [esp+0..28]  pusha block: edi esi ebp esp ebx edx ecx eax
;   [esp+32]     vector number
;   [esp+36]     error code (0 when the CPU pushes none)
;   [esp+40]     EIP   [esp+44] CS   [esp+48] EFLAGS
;   [esp+52]     old ESP   [esp+56] old SS
extern fault_handler_c

section .text

%assign i 0
%rep 32
fault_stub_%+i:
%if (i == 8) || (i == 10) || (i == 11) || (i == 12) || (i == 13) || (i == 14) || (i == 17) || (i == 21) || (i == 29) || (i == 30)
    push dword i            ; CPU already pushed the error code
%else
    push dword 0            ; dummy error code
    push dword i            ; vector number
%endif
    jmp fault_common
%assign i i+1
%endrep

fault_common:
    pusha
    push esp
    call fault_handler_c
    add esp, 8              ; never reached: the handler freezes
    cli
.hang:
    hlt
    jmp .hang

section .rodata
global fault_stub_table
fault_stub_table:
%assign i 0
%rep 32
    dd fault_stub_%+i
%assign i i+1
%endrep