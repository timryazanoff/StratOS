[bits 32]
global syscall_entry
extern syscall_dispatcher

syscall_entry:
    ; 1. Save segment registers
    push gs
    push fs
    push es
    push ds

    ; 2. Save general purpose registers
    pusha               ; Pushes EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI

    ; 3. Switch to Kernel Data Segment (0x10) for safe memory access
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    ; 4. Pass the stack pointer (which points to our pt_regs_t struct) as the first argument
    push esp

    ; 5. Call the C dispatcher
    call syscall_dispatcher

    ; 6. Clean up the argument
    add esp, 4

    ; 7. Restore registers and segments
    popa
    pop ds
    pop es
    pop fs
    pop gs

    ; 8. Return from interrupt
    iret