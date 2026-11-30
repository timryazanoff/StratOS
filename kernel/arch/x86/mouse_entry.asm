[BITS 32]

section .text

global mouse_entry
extern mouse_callback

; IRQ12 entry: save registers, call the C callback, EOI both PICs, return
mouse_entry:
    pushad
    cld
    call mouse_callback
    mov al, 0x20
    out 0xA0, al          ; EOI to slave PIC (IRQ12 lives there)
    out 0x20, al          ; EOI to master PIC (cascade)
    popad
    iret