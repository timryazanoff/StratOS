; ============================================================
; StratOS Dumb VBR
; Loads 64 sectors (32KB) from LBA 2049 to 0000:8000.
; Preserves BPB at offset 3..89 for partition validity.
; ============================================================
BITS 16
ORG 0x7C00

start:
    jmp short vbr_entry
    nop
    
    ; BPB Placeholder (87 bytes). build.sh preserves the real BPB here.
    times 87 db 0

vbr_entry:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld
    
    mov [boot_drv], dl

    ; Read 64 sectors (32KB) from LBA 2049 to 0000:8000
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drv]
    int 0x13
    jnc read_success

    ; Print error code (AH) if it fails
    mov si, msg_err
    call print_str
    mov al, ah
    call print_hex
    jmp vbr_halt

read_success:
    mov dl, [boot_drv]
    jmp 0x0000:0x8000

print_str:
    lodsb
    test al, al
    jz print_str_done
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp print_str
print_str_done:
    ret

print_hex:
    mov bx, ax
    shr al, 4
    call print_nibble
    mov al, bl
    and al, 0x0F
    call print_nibble
    ret

print_nibble:
    cmp al, 9
    jbe print_num
    add al, 'A' - 10
    jmp print_char
print_num:
    add al, '0'
print_char:
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    ret

vbr_halt:
    cli
    hlt
    jmp vbr_halt

boot_drv db 0
msg_err  db 'VBR: Read fail AH=', 0

align 4
dap:
    db 0x10         ; DAP size
    db 0            ; reserved
    dw 127           ; 127 sectors ~ 63.5KB (Safe for all BIOS limits)
    dw 0x8000       ; offset
    dw 0x0000       ; segment
    dd 2049         ; Fixed LBA
    dd 0

times 510 - ($ - $$) db 0
dw 0xAA55