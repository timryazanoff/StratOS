BITS 16
ORG 0x7C00

STAGE2_SECTORS equ 64
STAGE2_START_LBA equ 1

jmp short start
nop

; ==========================================
; FAT12 BPB (Tells BIOS this is a 1.44MB Floppy)
; ==========================================
bpb_oem:        db "STRATOS "
bpb_bytes_sec:  dw 512
bpb_sec_clus:   db 1
bpb_res_sec:    dw 1
bpb_fats:       db 2
bpb_root_ent:   dw 224
bpb_tot_sec_16: dw 2880
bpb_media:      db 0xF0
bpb_fat_sz_16:  dw 9
bpb_sec_trk:    dw 18
bpb_heads:      dw 2
bpb_hidden:     dd 0
bpb_tot_sec_32: dd 0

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
    mov si, msg_stage1
    call print_string

    ; Reset disk
    mov dl, byte [boot_drive]
    xor ax, ax
    int 0x13
    jc short boot_error

    call load_stage2

    mov si, msg_loaded
    call print_string

    mov dl, byte [boot_drive]
    jmp 0x0000:0x8000

boot_error:
    mov si, msg_error
    call print_string
halt:
    jmp halt

load_stage2:
    mov word [current_lba], STAGE2_START_LBA
    mov word [remaining], STAGE2_SECTORS
    
    ; Start loading at physical 0x8000 (Segment 0x0800)
    mov ax, 0x0800
    mov es, ax

.next_sector:
    cmp word [remaining], 0
    je .done

    mov ax, word [current_lba]
    call lba_to_chs

    xor bx, bx          ; Offset is ALWAYS 0 to prevent DMA boundary crossing!
    mov ax, 0x0201      ; Read 1 sector
    mov dl, byte [boot_drive]
    int 0x13
    jc boot_error

    ; Advance segment by 0x20 (512 bytes / 16 bytes per paragraph)
    mov ax, es
    add ax, 0x20
    mov es, ax

    inc word [current_lba]
    dec word [remaining]
    jmp .next_sector

.done:
    ret

lba_to_chs:
    xor dx, dx
    mov bx, 18          ; Sectors per track
    div bx
    inc dl
    mov cl, dl          ; Sector
    
    xor dx, dx
    mov bx, 2           ; Heads
    div bx
    mov ch, al          ; Cylinder
    mov dh, dl          ; Head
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
current_lba dw 0
remaining dw 0

msg_stage1 db 'StratOS (C) 2026, 2027', 13, 10, 0
msg_loaded db 'Stage 2 loaded', 13, 10, 0
msg_error db 'CHS boot error', 13, 10, 0

times 510 - ($ - $$) db 0
dw 0xAA55