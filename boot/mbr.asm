; ============================================================
; StratOS - Master Boot Record (MBR)
; Relocates itself, finds the active partition, loads its
; VBR to 0x7C00, and jumps to it.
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
    
    mov [boot_drive], dl

    ; Relocate MBR to 0x0600 so we can load VBR to 0x7C00
    mov si, 0x7C00
    mov di, 0x0600
    mov cx, 256
    rep movsw
    jmp 0x0000:relocated

relocated:
    ; Scan partition table for active partition (0x80)
    mov si, 0x0600 + 0x1BE  ; Start of partition table
    mov cx, 4               ; 4 entries

.scan_loop:
    cmp byte [si], 0x80     ; Active flag
    je .found_active
    add si, 16              ; Next entry
    loop .scan_loop
    
    ; No active partition found
    mov si, msg_no_active
    call print_string
    jmp halt

.found_active:
    ; SI points to the active partition entry
    ; Offset 8 is the LBA start (32-bit)
    mov eax, [si + 8]
    mov [vbr_lba], eax
    
    ; Read VBR (1 sector) to 0x7C00
    mov word [dap_cnt], 1
    mov word [dap_off], 0x7C00
    mov word [dap_seg], 0x0000
    mov eax, [vbr_lba]
    mov [dap_lba], eax
    
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc .read_error
    
    ; Check VBR signature
    cmp word [0x7C00 + 510], 0xAA55
    jne .read_error
    
    ; Jump to VBR
    mov dl, [boot_drive]
    jmp 0x0000:0x7C00

.read_error:
    mov si, msg_read_err
    call print_string

halt:
    cli
    hlt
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

boot_drive  db 0
vbr_lba     dd 0
msg_no_active db 'No active partition', 13, 10, 0
msg_read_err  db 'VBR read error', 13, 10, 0

dap:
    db 0x10
    db 0
dap_cnt     dw 0
dap_off     dw 0
dap_seg     dw 0
dap_lba     dd 0
    dd 0

; Pad to exactly 446 bytes so we don't overwrite the partition table
times 446 - ($ - $$) db 0
; Pad the rest (will be overwritten by Setup Wizard's partition preservation)
times 510 - ($ - $$) db 0
dw 0xAA55