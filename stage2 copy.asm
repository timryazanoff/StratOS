; ============================================================
; StratOS - El Torito CD Stage 2 [FINAL PRODUCTION]
; Entered at 0000:8000. Locates KERNEL.BIN in the ISO9660 root,
; loads it to 0x20000, detects memory, sets VESA, enters
; protected mode, relocates the kernel to 1 MB and jumps.
; ============================================================
BITS 16
ORG 0x8000

CD_SEC              equ 2048
SCRATCH             equ 0x0500
PVD_BUF             equ 0x0000
DIR_BUF             equ 0x0800
DAP_BUF             equ 0x1000
MAX_DIR_SEC         equ 64
KERNEL_ENTRY        equ 0x100000
KERNEL_MAX_SEC      equ 256             ; 512 KB cap
KERNEL_MAX_BYTES    equ 512 * 1024
CHUNK_SEC           equ 16              ; 32 KB per extended read
CODE_SEG            equ gdt_code - gdt_start
DATA_SEG            equ gdt_data - gdt_start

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

    ; NO INT 13h EXTENSIONS CHECK HERE! 
    ; Older 486/Pentium BIOSes in 86Box fail AH=41h but support AH=42h.
    ; We just blindly attempt the read later. If it fails, it jumps to boot_error.

    call enable_a20

    ; ---- PVD ----
    mov dword [req_lba], 16
    mov word  [req_cnt], 1
    mov word  [req_seg], SCRATCH
    mov word  [req_off], PVD_BUF
    call cd_read
    jc boot_error

    mov ax, SCRATCH
    mov es, ax
    mov si, PVD_BUF + 1
    mov di, sig_cd001
    mov cx, 5
    call mem_equal
    jc boot_error

    mov eax, [es:PVD_BUF + 156 + 2]
    mov [root_lba], eax
    mov eax, [es:PVD_BUF + 156 + 10]
    mov [root_len], eax
    test eax, eax
    jz boot_error

    ; ---- locate KERNEL.BIN ----
    mov di, name_kernel
    call iso_find
    jc boot_error

    mov eax, [file_len]
    test eax, eax
    jz boot_error
    cmp eax, KERNEL_MAX_BYTES
    jbe .bytes_ok
    mov eax, KERNEL_MAX_BYTES
.bytes_ok:
    mov [kern_bytes], eax

    ; ---- load it in 32 KB chunks ----
    mov eax, [file_len]
    add eax, CD_SEC - 1
    shr eax, 11                         ; divide by 2048
    cmp eax, KERNEL_MAX_SEC
    jbe .sec_ok
    mov eax, KERNEL_MAX_SEC
.sec_ok:
    mov [kern_sec], eax

    mov eax, [file_lba]
    mov [cur_lba], eax
    mov word [load_seg], 0x2000

.load_loop:
    cmp dword [kern_sec], 0
    je .load_done

    mov eax, CHUNK_SEC
    cmp eax, [kern_sec]
    jbe .chunk_ok
    mov eax, [kern_sec]
.chunk_ok:
    mov [req_cnt], ax
    mov eax, [cur_lba]
    mov [req_lba], eax
    mov ax, [load_seg]
    mov [req_seg], ax
    mov word [req_off], 0

    call cd_read
    jc boot_error

    movzx eax, word [req_cnt]
    add [cur_lba], eax
    sub [kern_sec], eax
    shl eax, 7                          ; sectors * 2048 / 16 = paragraphs
    add [load_seg], ax
    jmp .load_loop

.load_done:
    xor ax, ax
    mov es, ax
    mov si, msg_kernel_loaded
    call print_string

    ; ==========================================
    ; E820 MEMORY MAP DETECTION (SAFE STASH AT 0x10000)
    ; ==========================================
    mov ah, 0x0E
    mov al, 'E'
    xor bx, bx
    int 0x10

    mov ax, 0x1000       ; Segment 0x1000 = Physical 0x10000 (Safe from 0x8000 bootloader!)
    mov es, ax
    xor di, di
    mov dword [es:di], 0 ; Clear 32-bit count at 0x10000
    mov di, 4            ; Map entries start at 0x10004
    xor ebx, ebx
.cd_e820_loop:
    mov eax, 0x0000E820
    mov ecx, 24
    mov edx, 0x534D4150
    int 0x15
    jc .cd_e820_done
    cmp eax, 0x534D4150
    jne .cd_e820_done

    push di
    xor di, di
    inc dword [es:di]    ; Increment 32-bit count at 0x10000
    pop di

    add di, 24
    test ebx, ebx
    jz .cd_e820_done
    jmp .cd_e820_loop
.cd_e820_done:
    mov ah, 0x0E
    mov al, 'F'
    xor bx, bx
    int 0x10

    mov si, msg_memory_detected
    call print_string

    ; ---- VESA VBE 2.0: 640x480x256, linear framebuffer ----
    xor ax, ax
    mov es, ax
    mov di, 0x7E00
    mov ax, 0x4F01
    mov cx, 0x0101
    int 0x10
    cmp ax, 0x004F
    jne boot_error

    mov ax, 0x4F02
    mov bx, 0x4101
    int 0x10
    cmp ax, 0x004F
    jne boot_error

    ; ---- protected mode ----
    cli
    lgdt [gdt_pointer]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp CODE_SEG:protected_mode

boot_error:
    mov ax, 0x0003
    int 0x10
    xor ax, ax
    mov ds, ax
    mov si, msg_error
    call print_string
.halt:
    cli
    hlt
    jmp .halt

; ------------------------------------------------------------
; A20: BIOS first, keyboard-controller fallback
; ------------------------------------------------------------
enable_a20:
    mov ax, 0x2401
    int 0x15
    jnc .a20_done
    cli
    call .wait_in
    mov al, 0xAD
    out 0x64, al
    call .wait_in
    mov al, 0xD0
    out 0x64, al
    call .wait_out
    in al, 0x60
    push ax
    call .wait_in
    mov al, 0xD1
    out 0x64, al
    call .wait_in
    pop ax
    or al, 0x02
    out 0x60, al
    call .wait_in
    mov al, 0xAE
    out 0x64, al
    call .wait_in
.a20_done:
    ret

.wait_in:
    in al, 0x64
    test al, 2
    jnz .wait_in
    ret

.wait_out:
    in al, 0x64
    test al, 1
    jz .wait_out
    ret

; ------------------------------------------------------------
; cd_read / mem_equal / name_match / iso_find
; ------------------------------------------------------------
cd_read:
    pusha
    push ds
    push es
    mov dl, [boot_drive]
    mov ax, SCRATCH
    mov es, ax
    mov di, DAP_BUF
    mov byte [es:di], 0x10
    mov byte [es:di + 1], 0
    mov ax, [req_cnt]
    mov [es:di + 2], ax
    mov ax, [req_off]
    mov [es:di + 4], ax
    mov ax, [req_seg]
    mov [es:di + 6], ax
    mov eax, [req_lba]
    mov [es:di + 8], eax
    mov dword [es:di + 12], 0
    mov ax, SCRATCH
    mov ds, ax
    mov si, DAP_BUF
    mov ah, 0x42
    int 0x13
    pop es
    pop ds
    popa
    ret

mem_equal:
    push ax
    push cx
    push si
    push di
.loop:
    mov al, [es:si]
    cmp al, [di]
    jne .ne
    inc si
    inc di
    dec cx
    jnz .loop
    clc
    pop di
    pop si
    pop cx
    pop ax
    ret
.ne:
    stc
    pop di
    pop si
    pop cx
    pop ax
    ret

name_match:
    push ax
    push bx
    push dx
    push si
    push di
    xor dx, dx
    mov bx, di
.tlen:
    cmp byte [bx], 0
    je .tlen_done
    inc bx
    inc dx
    jmp .tlen
.tlen_done:
    cmp cl, dl
    je .cmp
    mov al, dl
    add al, 2
    cmp cl, al
    jne .no
    mov bx, si
    add bx, dx
    cmp byte [es:bx], ';'
    jne .no
.cmp:
    test dx, dx
    jz .yes
.loop:
    mov al, [es:si]
    cmp al, 'a'
    jb .upper
    cmp al, 'z'
    ja .upper
    sub al, 32
.upper:
    cmp al, [di]
    jne .no
    inc si
    inc di
    dec dx
    jnz .loop
.yes:
    clc
    pop di
    pop si
    pop dx
    pop bx
    pop ax
    ret
.no:
    stc
    pop di
    pop si
    pop dx
    pop bx
    pop ax
    ret

iso_find:
    push bp
    mov [target_ptr], di
    mov eax, [root_lba]
    mov [cur_lba], eax
    mov eax, [root_len]
    cmp eax, MAX_DIR_SEC * CD_SEC
    jbe .rl_ok
    mov eax, MAX_DIR_SEC * CD_SEC
.rl_ok:
    mov [dir_left], eax
.sector:
    mov eax, [dir_left]
    test eax, eax
    jz .notfound
    mov eax, [cur_lba]
    mov [req_lba], eax
    mov word [req_cnt], 1
    mov word [req_seg], SCRATCH
    mov word [req_off], DIR_BUF
    call cd_read
    jc .notfound
    mov ax, SCRATCH
    mov es, ax
    mov bx, DIR_BUF
.record:
    mov al, [es:bx]
    test al, al
    jz .next_sector
    mov cl, [es:bx + 32]
    test cl, cl
    jz .advance
    push bx
    lea si, [bx + 33]
    mov di, [target_ptr]
    call name_match
    pop bx
    jnc .found
.advance:
    xor ah, ah
    mov al, [es:bx]
    add bx, ax
    cmp bx, DIR_BUF + CD_SEC
    jb .record
.next_sector:
    inc dword [cur_lba]
    mov eax, [dir_left]
    cmp eax, CD_SEC
    jbe .notfound
    sub eax, CD_SEC
    mov [dir_left], eax
    jmp .sector
.found:
    mov eax, [es:bx + 2]
    mov [file_lba], eax
    mov eax, [es:bx + 10]
    mov [file_len], eax
    clc
    pop bp
    ret
.notfound:
    stc
    pop bp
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

boot_drive  db 0
req_lba     dd 0
req_cnt     dw 0
req_seg     dw 0
req_off     dw 0
root_lba    dd 0
root_len    dd 0
cur_lba     dd 0
dir_left    dd 0
file_lba    dd 0
file_len    dd 0
target_ptr  dw 0
kern_sec    dd 0
kern_bytes  dd 0
load_seg    dw 0

sig_cd001   db 'CD001'
name_kernel db 'KERNEL.BIN', 0

msg_kernel_loaded   db 'Kernel loaded', 13, 10, 0
msg_memory_detected db 'Memory detected', 13, 10, 0
msg_error   db 'Error. This version of StratOS is not available on your machine.', 13, 10, 0

gdt_start:
    dq 0
gdt_code:
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 0x9A
    db 0xCF
    db 0x00
gdt_data:
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 0x92
    db 0xCF
    db 0x00
gdt_end:

gdt_pointer:
    dw gdt_end - gdt_start - 1
    dd gdt_start

; ============================================================
BITS 32
protected_mode:
    mov ax, DATA_SEG
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x7C00
    cld

    ; relocate kernel 0x20000 -> 0x100000, using the real loaded size
    mov esi, 0x20000
    mov edi, KERNEL_ENTRY
    mov ecx, [kern_bytes]
    add ecx, 3
    shr ecx, 2
    rep movsd

    jmp KERNEL_ENTRY