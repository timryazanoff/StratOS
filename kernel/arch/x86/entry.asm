[BITS 32]
[extern kernel_main]
[extern _bss_start]
[extern _bss_end]

section .text
global _start

_start:
    ; Set up the 32-bit kernel stack
    mov esp, kernel_stack_top

    ; Zero the BSS section
    ; The C standard guarantees uninitialized globals are zero.
    ; The bootloader does not do this for us, so we must.
    mov edi, _bss_start
    mov ecx, _bss_end
    sub ecx, edi          ; ECX = BSS size in bytes
    mov edx, ecx          ; Save size for remainder calculation

    ; Zero full 4-byte chunks
    shr ecx, 2            ; ECX = number of dwords
    xor eax, eax          ; EAX = 0
    cld                   ; Ensure direction flag is clear (increment EDI)
    rep stosd             ; Store EAX into [EDI], ECX times

    ; Zero any remaining bytes (0-3)
    mov ecx, edx
    and ecx, 3            ; ECX = size % 4
    rep stosb

    ; Call the C main function
    call kernel_main

    ; If kernel_main ever returns, halt the CPU safely
.hang:
    cli
    hlt
    jmp .hang

section .bss
align 16
kernel_stack_bottom:
    resb 16384 ; Reserve 16 KB for the kernel stack
kernel_stack_top: