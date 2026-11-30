; ============================================================
; StratOS - Universal Stage 2 (CD-ROM & HDD Raw Injection)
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
KERNEL_MAX_SEC      equ 1024            
KERNEL_MAX_BYTES    equ 512 * 1024
CHUNK_SEC           equ 16              
KERNEL_RAW_LBA      equ 130048          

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
    call enable_a20

    ; ==========================================
    ; THE UNIVERSAL PROBE (Ignore DL, trust the silicon)
    ; ==========================================
    mov dword [req_lba], 16
    mov word  [req_cnt], 1
    mov word  [req_seg], SCRATCH
    mov word  [req_off], PVD_BUF
    call cd_read
    jc .is_hdd                  

    mov ax, SCRATCH
    mov es, ax
    mov si, PVD_BUF + 1
    mov di, sig_cd001
    mov cx, 5
    call mem_equal
    jc .is_hdd                  

    jmp .is_cd

; ============================================================
; PATH B: HDD (Raw LBA Injection with Size Sentinel)
; ============================================================
.is_hdd:
; 1. Read the 4-byte size sentinel from LBA 130048 into SCRATCH:0
mov dword [req_lba], KERNEL_RAW_LBA
mov word  [req_cnt], 1
mov word  [req_seg], SCRATCH
mov word  [req_off], 0
call cd_read
jc boot_error

; 2. Extract the exact kernel size from SCRATCH:0
mov ax, SCRATCH
mov es, ax
mov eax, [es:0]
mov [kern_bytes], eax

; 3. Calculate exact sectors needed (ceil(kern_bytes / 512))
add eax, 511
shr eax, 9
mov [kern_sec], eax

; 4. Set LBA to 130049 (right after the sentinel) and load
mov eax, KERNEL_RAW_LBA
inc eax
mov [cur_lba], eax
mov word [load_seg], 0x2000

.hdd_load_loop:
    cmp dword [kern_sec], 0
    je .kernel_loaded
    
    mov eax, CHUNK_SEC
    cmp eax, [kern_sec]
    jbe .hdd_chunk_ok
    mov eax, [kern_sec]
.hdd_chunk_ok:
    mov [req_cnt], ax
    
    push ds
    mov ax, SCRATCH
    mov es, ax
    mov di, DAP_BUF
    mov byte [es:di], 0x10
    mov byte [es:di + 1], 0
    mov ax, [req_cnt]
    mov [es:di + 2], ax
    mov word [es:di + 4], 0
    mov ax, [load_seg]
    mov [es:di + 6], ax
    mov eax, [cur_lba]
    mov [es:di + 8], eax
    mov dword [es:di + 12], 0
    
    mov ax, SCRATCH
    mov ds, ax
    mov si, DAP_BUF
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    pop ds
    jc boot_error
    
    movzx eax, word [req_cnt]
    add [cur_lba], eax
    sub dword [kern_sec], eax
    shl ax, 5                           
    add [load_seg], ax
    jmp .hdd_load_loop

; ============================================================
; PATH A: CD-ROM (ISO9660)
; ============================================================
.is_cd:
    mov eax, [es:PVD_BUF + 156 + 2]
    mov [root_lba], eax
    mov eax, [es:PVD_BUF + 156 + 10]
    mov [root_len], eax
    test eax, eax
    jz boot_error

    mov di, name_kernel
    call iso_find
    jc boot_error

    mov eax, [file_len]
    test eax, eax
    jz boot_error
    cmp eax, KERNEL_MAX_BYTES
    jbe .cd_bytes_ok
    mov eax, KERNEL_MAX_BYTES
.cd_bytes_ok:
    mov [kern_bytes], eax

    mov eax, [file_len]
    add eax, CD_SEC - 1
    shr eax, 11                         
    cmp eax, KERNEL_MAX_SEC
    jbe .cd_sec_ok
    mov eax, KERNEL_MAX_SEC
.cd_sec_ok:
    mov [kern_sec], eax
    mov eax, [file_lba]
    mov [cur_lba], eax
    mov word [load_seg], 0x2000

.cd_load_loop:
    cmp dword [kern_sec], 0
    je .kernel_loaded
    
    mov eax, CHUNK_SEC
    cmp eax, [kern_sec]
    jbe .cd_chunk_ok
    mov eax, [kern_sec]
.cd_chunk_ok:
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
    shl eax, 7                          
    add [load_seg], ax
    jmp .cd_load_loop

; ============================================================
; CONVERGENCE
; ============================================================
.kernel_loaded:
    xor ax, ax
    mov es, ax
    mov si, msg_kernel_loaded
    call print_string

    mov ax, 0x1000
    mov es, ax
    xor di, di
    mov dword [es:di], 0
    mov di, 4
    xor ebx, ebx
.e820_loop:
    mov eax, 0x0000E820
    mov ecx, 24
    mov edx, 0x534D4150
    int 0x15
    jc .e820_done
    cmp eax, 0x534D4150
    jne .e820_done
    push di
    xor di, di
    inc dword [es:di]
    pop di
    add di, 24
    test ebx, ebx
    jz .e820_done
    jmp .e820_loop
.e820_done:
    mov si, msg_memory_detected
    call print_string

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
    dw 0xFFFF, 0x0000
    db 0x00, 0x9A, 0xCF, 0x00
gdt_data:
    dw 0xFFFF, 0x0000
    db 0x00, 0x92, 0xCF, 0x00
gdt_end:
gdt_pointer:
    dw gdt_end - gdt_start - 1
    dd gdt_start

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
    mov esi, 0x20000
    mov edi, KERNEL_ENTRY
    mov ecx, [kern_bytes]
    add ecx, 3
    shr ecx, 2
    rep movsd
    jmp KERNEL_ENTRY