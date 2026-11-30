; ============================================================
; StratOS - FAT32 Volume Boot Record (HALT TEST)
; ============================================================
BITS 16
ORG 0x7C00

STAGE2_SECTORS  equ 64
STAGE2_OFFSET   equ 0x8000
BI_MAGIC        equ 0x5342
BI_BASE         equ 0x0500

    jmp short start
    nop
times 87 db 0

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    cld

    mov [boot_drive], dl
    cmp word [BI_BASE], BI_MAGIC
    jne .no_info
    mov al, [BI_BASE + 2]
    mov [boot_drive], al
    mov eax, [BI_BASE + 4]
    mov [part_base], eax
.no_info:
    mov eax, [part_base]
    test eax, eax
    jnz .have_base
    mov eax, [0x7C00 + 0x1C]
    mov [part_base], eax
.have_base:
    test eax, eax
    jz err_base

    mov si, msg_vbr
    call print_string

    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [boot_drive]
    int 0x13
    jc err_ext
    cmp bx, 0xAA55
    jne err_ext
    test cx, 1
    jz err_ext

    mov eax, [part_base]
    inc eax
    mov [dap_lba], eax
    mov word [dap_cnt], STAGE2_SECTORS
    mov word [dap_off], STAGE2_OFFSET
    mov word [dap_seg], 0x0000
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc err_read

    ; (Right after the INT 13h read success check)
    mov si, msg_ok
    call print_string

    ; Restore the jump to Stage 2
    mov dl, [boot_drive]
    jmp 0x0000:0x8000

err_base:
    mov si, msg_base
    jmp die
err_ext:
    mov si, msg_ext
    jmp die
err_read:
    mov si, msg_read
die:
    call print_string
.halt:
    cli
    hlt
    jmp .halt

print_string:
    pusha
    push ds
    xor ax, ax
    mov ds, ax
.next:
    lodsb
    or al, al
    jz .done
    mov ah, 0x0E
    mov bh, 0
    int 0x10
    jmp .next
.done:
    pop ds
    popa
    ret

boot_drive  db 0
part_base   dd 0
dap:
    db 0x10
    db 0
dap_cnt     dw 0
dap_off     dw 0
dap_seg     dw 0
dap_lba     dd 0
    dd 0

msg_vbr     db 'VBR', 13, 10, 0
msg_ok      db 'Stage 2 loaded', 13, 10, 0
msg_halt    db 'VBR HALT', 13, 10, 0
msg_base    db 'VBR: no base LBA', 13, 10, 0
msg_ext     db 'VBR: no INT13 ext', 13, 10, 0
msg_read    db 'VBR: read error', 13, 10, 0

times 510 - ($ - $$) db 0
dw 0xAA55