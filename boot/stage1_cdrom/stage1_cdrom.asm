[BITS 16]
ORG 0x7C00

; Stage 2 is at LBA 1 within the boot image (32KB = 64 sectors)
STAGE2_LBA equ 1
STAGE2_SIZE equ 64

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00

    mov byte [boot_drive], dl

    mov si, msg_cdrom_boot
    call print_string

    ; Check for INT 13h extensions
    mov ah, 0x41
    mov bx, 0x55AA
    int 0x13
    jc .no_extensions
    cmp bx, 0xAA55
    jne .no_extensions

    mov si, msg_ext_ok
    call print_string

    ; Load Stage 2
    call load_stage2

    mov si, msg_stage2_loaded
    call print_string

    ; Jump to Stage 2
    mov dl, byte [boot_drive]
    jmp 0x0000:0x8000

.no_extensions:
    mov si, msg_no_ext
    call print_string
    jmp halt

halt:
    cli
    hlt
    jmp halt

load_stage2:
    ; Disk Address Packet
    mov si, dap
    mov word [si], 0x0010
    mov word [si+2], STAGE2_SIZE
    mov word [si+4], 0x8000
    mov word [si+6], 0x0000
    mov dword [si+8], STAGE2_LBA
    mov dword [si+12], 0

    mov ah, 0x42
    mov dl, byte [boot_drive]
    int 0x13
    jc .read_error

    ret

.read_error:
    mov si, msg_read_error
    call print_string
    jmp halt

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

msg_cdrom_boot db 'CD Boot', 13, 10, 0
msg_ext_ok db 'INT13h OK', 13, 10, 0
msg_no_ext db 'No INT13h', 13, 10, 0
msg_stage2_loaded db 'Stage 2 loaded', 13, 10, 0
msg_read_error db 'Read err', 13, 10, 0

dap:
    dw 0x0010
    dw 0
    dd 0
    dd 0
    dd 0

times 510-($-$$) db 0
dw 0xAA55