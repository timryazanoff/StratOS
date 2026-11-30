; ============================================================
; StratOS Stage 1.5 — Real Mode Stub (VBE + E820 + A20 + PM)
; ============================================================
BITS 16

section .text_entry
global s15_start
extern s15_main
extern __bss_start
extern __bss_end

s15_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    cld
    sti

    mov [boot_drv], dl

    ; ---- A20 Gate ----
    mov ax, 0x2401
    int 0x15
    jnc .a20_done
    in al, 0x92
    or al, 0x02
    and al, 0xFE
    out 0x92, al
.a20_done:

    ; ---- E820 Memory Map (at 0x1000) ----
    mov ax, 0x1000
    mov es, ax
    xor di, di
    mov dword [es:di], 0      ; count = 0
    add di, 4
    xor ebx, ebx
.e820_loop:
    mov eax, 0x0000E820
    mov ecx, 24
    mov edx, 0x534D4150       ; 'SMAP'
    int 0x15
    jc .e820_done
    cmp eax, 0x534D4150
    jne .e820_done
    
    push di
    xor di, di
    inc dword [es:di]         ; increment count
    pop di
    
    add di, 24
    test ebx, ebx
    jz .e820_done
    jmp .e820_loop
.e820_done:

    ; ---- Print Stage 1.5 Message ----
    mov si, msg_s15
    call print_string

    ; ---- VBE VBE 2.0: 640x480x8bpp (at 0x7E00) ----
    xor ax, ax
    mov es, ax
    mov di, 0x7E00            
    mov ax, 0x4F01
    mov cx, 0x0101            ; 640x480x256 colors
    int 0x10
    cmp ax, 0x004F
    jne .vbe_fail
    
    mov ax, 0x4F02
    mov bx, 0x4101            ; Set mode + LFB bit
    int 0x10
    cmp ax, 0x004F
    jne .vbe_fail
    jmp .vbe_ok
.vbe_fail:
    mov si, msg_vbe_fail
    call print_string
    cli
    hlt
    jmp .vbe_fail
.vbe_ok:

    ; ---- Enter Protected Mode ----
    cli
    lgdt [gdt_ptr]
    mov eax, cr0
    or eax, 1
    mov cr0, eax

    db 0x66, 0xEA
    dd s15_pm32
    dw 0x08

print_string:
    pusha
.next:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp .next
.done:
    popa
    ret

boot_drv db 0
msg_s15      db 'StratOS Stage 1.5: Probing silicon...', 13, 10, 0
msg_vbe_fail db 'VBE handoff failed!', 13, 10, 0

align 8
gdt_start:
    dq 0
gdt_code:
    dw 0xFFFF, 0x0000
    db 0x00, 0x9A, 0xCF, 0x00
gdt_data:
    dw 0xFFFF, 0x0000
    db 0x00, 0x92, 0xCF, 0x00
gdt_end:
gdt_ptr:
    dw gdt_end - gdt_start - 1
    dd gdt_start

; ============================================================
BITS 32
s15_pm32:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x7C00
    cld

    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    shr ecx, 2
    xor eax, eax
    rep stosd

    call s15_main

.park:
    cli
    hlt
    jmp .park