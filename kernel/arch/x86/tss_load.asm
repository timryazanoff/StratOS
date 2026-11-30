[BITS 32]

section .text

global tss_flush

; void tss_flush(uint16_t selector);
tss_flush:
    mov ax, [esp + 4]    ; Get TSS selector from stack
    ltr ax               ; Load Task Register with TSS selector
    ret