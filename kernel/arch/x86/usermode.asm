[BITS 32]

section .text

global enter_usermode

; For iret to Ring 3, stack layout (low to high addresses):
;   SS
;   ESP
;   EFLAGS
;   CS
;   EIP
;
; So we push in REVERSE order (last pushed = top of stack = first popped):
;   1. EIP (pushed last, at top)
;   2. CS
;   3. EFLAGS
;   4. ESP
;   5. SS (pushed first, at bottom)

enter_usermode:
    cli
    
    mov eax, [esp + 4]   ; entry_point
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
    push eax                 ; EIP (top)
    
    iret