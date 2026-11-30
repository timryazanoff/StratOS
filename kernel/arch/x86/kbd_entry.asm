[BITS 32]

section .text

global keyboard_entry
extern keyboard_callback

; IRQ1 entry: save registers, call the C callback, EOI the master PIC, return
keyboard_entry:
    pushad
    cld
    call keyboard_callback
    mov al, 0x20
    out 0x20, al          ; EOI to master PIC (IRQ1 lives there)
    popad
    iret