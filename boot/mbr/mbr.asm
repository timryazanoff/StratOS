; ============================================================
; StratOS - Master Boot Record (512 bytes)
; Relocates to 0000:0600, finds the active partition, loads its
; first sector to 0000:7C00, jumps.
;
; Publishes a boot-info block at 0000:0500 so later stages never
; depend on a register surviving BIOS calls:
;   +0 dw magic 0x5342   +2 db boot drive   +4 dd partition LBA
; ============================================================
BITS 16
ORG 0x0600

BI_MAGIC    equ 0x5342
BI_BASE     equ 0x0500

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    cld
    mov si, 0x7C00
    mov di, 0x0600
    mov cx, 256
    rep movsw
    jmp 0x0000:relocated

relocated:
    sti
    mov [boot_drive], dl
    mov word [BI_BASE], BI_MAGIC
    mov [BI_BASE + 2], dl

    mov si, msg_mbr
    call print_string
    xor ax, ax
    mov ds, ax
    mov al, [boot_drive]
    call print_hex8
    mov si, msg_crlf
    call print_string

    xor ax, ax
    mov ds, ax
    mov si, part_table
    mov cx, 4
.scan:
    cmp byte [si], 0x80
    je .found
    add si, 16
    dec cx
    jnz .scan
    jmp err_noboot

.found:
    mov [part_ptr], si
    mov eax, [si + 8]
    mov [BI_BASE + 4], eax

    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [boot_drive]
    int 0x13
    jc .use_chs
    cmp bx, 0xAA55
    jne .use_chs
    test cx, 1
    jz .use_chs

    xor ax, ax
    mov ds, ax
    mov si, [part_ptr]
    mov eax, [si + 8]
    mov [dap_lba], eax
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc err_read
    jmp .verify

.use_chs:
    xor ax, ax
    mov ds, ax
    mov si, [part_ptr]
    mov dh, [si + 1]
    mov cx, [si + 2]
    mov dl, [boot_drive]
    mov bx, 0x7C00
    mov ax, 0x0201
    int 0x13
    jc err_read

.verify:
    xor ax, ax
    mov ds, ax
    cmp word [0x7C00 + 510], 0xAA55
    jne err_sig
    mov si, [part_ptr]
    mov dl, [boot_drive]
    jmp 0x0000:0x7C00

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

; two hex digits, clobber-safe: original saved on the stack
print_hex8:
    push ax
    push bx
    push cx
    push dx
    push ax
    shr al, 4
    call .nib
    pop ax
    and al, 0x0F
    call .nib
    pop dx
    pop cx
    pop bx
    pop ax
    ret
.nib:
    cmp al, 10
    jb .d
    add al, 'A' - 10
    jmp .o
.d:
    add al, '0'
.o:
    mov ah, 0x0E
    mov bh, 0
    int 0x10
    ret

err_noboot:
    mov si, msg_noboot
    jmp die
err_read:
    mov si, msg_read
    jmp die
err_sig:
    mov si, msg_sig
die:
    xor ax, ax
    mov ds, ax
    call print_string
.halt:
    cli
    hlt
    jmp .halt

boot_drive  db 0
part_ptr    dw 0
dap:
    db 0x10
    db 0
    dw 1
    dw 0x7C00
    dw 0x0000
dap_lba:
    dq 0

msg_mbr     db 'MBR drv=', 0
msg_crlf    db 13, 10, 0
msg_noboot  db 'No active part', 13, 10, 0
msg_read    db 'VBR read err', 13, 10, 0
msg_sig     db 'Bad VBR sig', 13, 10, 0

times 440 - ($ - $$) db 0
disk_sig    dd 0x53545241
            dw 0
part_table:
    times 64 db 0
            dw 0xAA55