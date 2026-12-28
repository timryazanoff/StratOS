[BITS 32]
section .text
global enter_usermode

enter_usermode:
    cli
    mov ecx, [esp + 4]   ; entry_point (Saved in ECX to protect it)
    mov ebx, [esp + 8]   ; stack_pointer

    ; Set user data segments
    mov ax, 0x23
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    ; Push in reverse order so SS:ESP is at bottom
    push dword 0x23          ; SS (bottom)
    push ebx                 ; ESP
    push dword 0x202         ; EFLAGS (IF flag set)
    push dword 0x1B          ; CS
    push ecx                 ; EIP (top) - USING ECX!
    iret