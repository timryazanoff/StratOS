; ============================================================
; StratOS - HDD Stage 2 (Raw Kernel Loader)
; Entered at 0000:8000. Reads kernel from raw LBA, sets VESA,
; enters protected mode, relocates to 1 MB and jumps.
; ============================================================
BITS 16
ORG 0x8000

KERNEL_RAW_LBA    equ 130048
KERNEL_MAX_SEC    equ 1024            ; 512 KB cap
CHUNK_SEC         equ 64              ; 32 KB per extended read
CODE_SEG          equ gdt_code - gdt_start
DATA_SEG          equ gdt_data - gdt_start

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

    mov si, msg_stage2
    call print_string

    call enable_a20

    ; ---- Load Kernel from Raw LBA ----
    mov eax, KERNEL_RAW_LBA
    mov [cur_lba], eax
    mov word [load_seg], 0x2000       ; Load at 0x2000:0000 (Physical 0x20000)
    mov dword [kern_sec], KERNEL_MAX_SEC

.load_loop:
    cmp dword [kern_sec], 0
    je .load_done

    mov eax, CHUNK_SEC
    cmp eax, [kern_sec]
    jbe .chunk_ok
    mov eax, [kern_sec]
.chunk_ok:
    mov [req_cnt], ax
    
    mov word [dap_cnt], ax
    mov eax, [cur_lba]
    mov [dap_lba], eax
    mov ax, [load_seg]
    mov [dap_seg], ax
    mov word [dap_off], 0
    
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc boot_error
    
    movzx eax, word [req_cnt]
    add [cur_lba], eax
    sub dword [kern_sec], eax
    shl ax, 5                         ; sectors * 512 / 16 = paragraphs
    add [load_seg], ax
    jmp .load_loop

.load_done:
    mov si, msg_kernel_loaded
    call print_string

    ; ---- E820 Memory Map ----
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

    ; ---- VESA VBE 2.0 ----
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

    ; ---- Protected Mode ----
    cli
    lgdt [gdt_pointer]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp CODE_SEG:protected_mode

boot_error:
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
cur_lba     dd 0
kern_sec    dd 0
load_seg    dw 0
req_cnt     dw 0

dap:
    db 0x10
    db 0
dap_cnt     dw 0
dap_off     dw 0
dap_seg     dw 0
dap_lba     dd 0
    dd 0

msg_stage2          db 'HDD Stage 2', 13, 10, 0
msg_kernel_loaded   db 'Kernel loaded', 13, 10, 0
msg_memory_detected db 'Memory detected', 13, 10, 0
msg_error           db 'Boot Error!', 13, 10, 0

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
    mov esp, 0x90000
    
    ; Relocate kernel 0x20000 -> 0x100000
    mov esi, 0x20000
    mov edi, 0x100000
    mov ecx, 512 * 1024 / 4   ; 512KB in dwords
    rep movsd
    
    jmp 0x100000