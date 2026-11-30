[BITS 32]

section .text

global gdt_flush

; void gdt_flush(uint32_t pointer_address);
; pointer_address is passed on the stack by the C compiler.
gdt_flush:
    mov eax, [esp + 4]
    lgdt [eax]

    ; Reload data segment selectors.
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Reload code segment selector using a far jump.
    jmp 0x08:.flush_complete

.flush_complete:
    ret