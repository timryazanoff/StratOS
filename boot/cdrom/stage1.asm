; ============================================================
; StratOS - El Torito CD Stage 1  (no emulation)
; BIOS loads this 2048-byte sector at 0000:7C00.
; Locates STAGE2.BIN in the ISO9660 root directory, loads it
; to 0000:8000, and jumps there.
; ============================================================
BITS 16
ORG 0x7C00

CD_SEC          equ 2048
SCRATCH         equ 0x0500      ; physical 0x5000
PVD_BUF         equ 0x0000      ; 2048 bytes
DIR_BUF         equ 0x0800      ; 2048 bytes
DAP_BUF         equ 0x1000      ; 16 bytes
STAGE2_SEG      equ 0x0800      ; physical 0x8000
STAGE2_MAX_SEC  equ 64          ; 128 KB cap
MAX_DIR_SEC     equ 64          ; scan at most 128 KB of root dir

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

    ; ---- INT 13h extensions must be present (AH=41h/42h) ----
    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [boot_drive]
    int 0x13
    jc  boot_error
    cmp bx, 0xAA55
    jne boot_error
    test cx, 1
    jz  boot_error

    ; ---- Primary Volume Descriptor lives at LBA 16 ----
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

    ; ---- root directory record sits at PVD + 156 ----
    mov eax, [es:PVD_BUF + 156 + 2]     ; extent LBA
    mov [root_lba], eax
    mov eax, [es:PVD_BUF + 156 + 10]    ; data length
    mov [root_len], eax
    test eax, eax
    jz boot_error

    ; ---- locate STAGE2.BIN ----
    mov di, name_stage2
    call iso_find
    jc boot_error

    ; ---- load ceil(size / 2048) sectors, capped ----
    mov eax, [file_len]
    add eax, CD_SEC - 1
    shr eax, 11
    test eax, eax
    jz boot_error
    cmp eax, STAGE2_MAX_SEC
    jbe .cap_ok
    mov eax, STAGE2_MAX_SEC
.cap_ok:
    mov [req_cnt], ax
    mov eax, [file_lba]
    mov [req_lba], eax
    mov word [req_seg], STAGE2_SEG
    mov word [req_off], 0
    call cd_read
    jc boot_error

    mov si, msg_loaded
    call print_string
    mov dl, [boot_drive]
    jmp 0x0000:0x8000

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
; cd_read - extended read using req_lba / req_cnt / req_seg / req_off
; Entry: DS = 0.  Exit: CF set on failure. Preserves all registers.
; ------------------------------------------------------------
cd_read:
    pusha
    push ds
    push es
    mov dl, [boot_drive]            ; read while DS is still 0

    mov ax, SCRATCH
    mov es, ax
    mov di, DAP_BUF
    mov byte [es:di], 0x10          ; DAP size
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

; ------------------------------------------------------------
; mem_equal - compare CX bytes at ES:SI against DS:DI
; Exit: CF clear if equal.
; ------------------------------------------------------------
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

; ------------------------------------------------------------
; name_match - ES:SI = ISO name, CL = its length
;              DS:DI = NUL-terminated uppercase target
; Accepts "NAME" or "NAME;n". Exit: CF clear on match.
; ------------------------------------------------------------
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

; ------------------------------------------------------------
; iso_find - DS:DI = target filename. Walks the root directory.
; Exit: CF clear, file_lba / file_len filled.
; ------------------------------------------------------------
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
    jz .next_sector                 ; zero length = rest of sector is padding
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

sig_cd001   db 'CD001'
name_stage2 db 'STAGE2.BIN', 0
msg_stage1  db 'StratOS CD stage 1', 13, 10, 0
msg_loaded  db 'Stage 2 loaded', 13, 10, 0
msg_error   db 'CD boot error', 13, 10, 0

times 2048 - ($ - $$) db 0