BITS 16
ORG 0x7C00

STAGE2_SECTORS equ 64
STAGE2_START_LBA equ 1
SECTORS_PER_TRACK equ 18
HEADS equ 2

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov byte [boot_drive], dl

    ; HYBRID DETECTION: Check for LBA support (AH=41h)
    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, byte [boot_drive]
    int 0x13
    jc .no_lba
    cmp bx, 0xAA55
    jne .no_lba
    mov byte [use_lba], 1
    jmp .post_detect
.no_lba:
    mov byte [use_lba], 0

.post_detect:
    ; Reset disk
    mov dl, byte [boot_drive]
    xor ax, ax
    int 0x13
    jc short boot_error

    call load_stage2

    mov dl, byte [boot_drive]
    jmp 0x0000:0x8000

boot_error:
    mov si, msg_error
    call print_string
halt:
    jmp halt

load_stage2:
    cmp byte [use_lba], 1
    je .load_lba

.load_chs:
    ; Fallback for Floppies
    mov word [current_lba], STAGE2_START_LBA
    mov word [remaining], STAGE2_SECTORS
    mov word [buffer_offset], 0
.next_sector_chs:
    cmp word [remaining], 0
    je .done
    mov ax, 0x0800
    mov es, ax
    mov ax, word [current_lba]
    call lba_to_chs
    mov bx, word [buffer_offset]
    mov ax, 0x0201
    mov dl, byte [boot_drive]
    int 0x13
    jc boot_error
    add word [buffer_offset], 512
    inc word [current_lba]
    dec word [remaining]
    jmp .next_sector_chs

.load_lba:
    ; Fast path for Hard Drives
    mov dword [dap_lba], STAGE2_START_LBA
    mov word [dap_sectors], STAGE2_SECTORS
    mov word [dap_offset], 0x8000
    mov word [dap_segment], 0x0000
    mov ah, 0x42
    mov dl, byte [boot_drive]
    mov si, dap
    int 0x13
    jc boot_error

.done:
    ret

lba_to_chs:
    xor dx, dx
    mov bx, SECTORS_PER_TRACK
    div bx
    inc dl
    mov cl, dl
    xor dx, dx
    mov bx, HEADS
    div bx
    mov ch, al
    mov dh, dl
    ret

print_string:
    pusha
.next:
    lodsb
    or al, al
    jz .done
    mov ah, 0x0E
    xor bx, bx
    int 0x10
    jmp .next
.done:
    popa
    ret

boot_drive db 0
use_lba db 0
current_lba dw 0
remaining dw 0
buffer_offset dw 0
msg_error db 'Boot error', 13, 10, 0

dap:
    db 0x10
    db 0
dap_sectors:
    dw 0
dap_offset:
    dw 0
dap_segment:
    dw 0
dap_lba:
    dq 0

; Pad to exactly 446 bytes
times 446 - ($ - $$) db 0

; Dummy Partition Table (For Floppy boot. sfdisk will overwrite this on HDD)
db 0x80, 0x00, 0x01, 0x00, 0x7F, 0x00, 0x00, 0x00
dd 1
dd 100000
times 48 db 0

dw 0xAA55