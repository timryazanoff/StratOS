; ============================================================
; THROWAWAY test payload — stands in for KERNEL.BIN
; Flat binary, linked at 0x100000. Magic at +0, entry at +4.
; ============================================================
BITS 32
ORG 0x100000

    db 'S15K'               ; +0..+3  magic Stage 1.5 checks

start:                      ; +4  entry point
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov esp, 0x90000
    cld

    mov edi, 0xB8000 + (22 * 160)
    mov esi, msg
    mov ah, 0x5F            ; white on magenta
.wr:
    lodsb
    test al, al
    jz .park
    stosw
    jmp .wr
.park:
    cli
    hlt
    jmp .park

msg db 'KERNEL RUNNING AT 0x100000 - RUNG 5 PASSED', 0

times 2048 - ($ - $$) db 0