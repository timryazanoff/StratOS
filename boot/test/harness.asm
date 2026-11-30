; ============================================================
; THROWAWAY TEST HARNESS — not part of StratOS
; Boots a raw HDD image, loads 32 sectors from LBA 1 to 0x8000.
; ============================================================
BITS 16
ORG 0x7C00

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld
    mov [drv], dl

    mov si, dap
    mov ah, 0x42
    int 0x13
    jc .fail

    mov dl, [drv]
    jmp 0x0000:0x8000

.fail:
    mov si, msg_fail
.p:
    lodsb
    test al, al
    jz .h
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp .p
.h:
    cli
    hlt
    jmp .h

drv      db 0
msg_fail db 'HARNESS: read failed', 13, 10, 0

align 4
dap:
    db 0x10
    db 0
    dw 32          ; sectors to read (16 KB — plenty for Rungs 0-2)
    dw 0x8000      ; offset
    dw 0x0000      ; segment
    dd 1           ; start LBA
    dd 0

times 510 - ($ - $$) db 0
dw 0xAA55