; ============================================================
; StratOS - Hard disk Stage 2 [FINAL PRODUCTION]
; ============================================================
BITS 16
ORG 0x8000

%include "hdd_geom.inc"

KERNEL_ENTRY        equ 0x100000
CODE_SEG            equ gdt_code - gdt_start
DATA_SEG            equ gdt_data - gdt_start
MEMORY_MAP_SEGMENT  equ 0x1000

start:
cli
xor ax, ax
mov ds, ax
mov es, ax
mov ss, ax
mov sp, 0x7C00
cld

; Baseline
 mov ah, 0x0E
 mov al, 'Z'
 xor bx, bx
 int 0x10

 ; BRICK 1: A20 (Ultimate Fallback)
 mov ax, 0x2401
 int 0x15
 
 ; ALWAYS try Fast A20 (Port 0x92) - prevents 1MB wrap-around
 in al, 0x92
 or al, 0x02
 and al, 0xFE
 out 0x92, al

 ; If BIOS failed, also do the Keyboard Controller method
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
 mov ah, 0x0E
 mov al, 'A'
 xor bx, bx
 int 0x10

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

  ; BRICK 2: E820
 mov ah, 0x0E
 mov al, 'E'
 xor bx, bx
 int 0x10
 
 ; STASH AT 0x10000 (Segment 0x1000, Offset 0)
 ; DO NOT USE 0x8000, IT OVERWRITES THE BOOTLOADER!
 mov ax, 0x1000
 mov es, ax
 xor di, di
 mov dword [es:di], 0    ; Clear 32-bit count at 0x10000
 mov di, 4               ; Map starts at 0x10004
 xor ebx, ebx
 xor bp, bp
 mov edx, 0x534D4150     ; 'SMAP'
.e820_loop:
 mov eax, 0x0000E820
 mov ecx, 24
 int 0x15
 jc .e820_done
 cmp eax, 0x534D4150
 jne .e820_done
 
 ; Print a dot for every entry found
 mov ah, 0x0E
 mov al, '.'
 xor bx, bx
 int 0x10
 
 push di
 xor di, di
 inc dword [es:di]       ; Increment 32-bit count at 0x10000
 pop di
 add di, 24
 cmp ebx, 0
 je .e820_done
 jmp .e820_loop
.e820_done:
 mov ah, 0x0E
 mov al, 'F'
 xor bx, bx
 int 0x10

 ; BRICK 4: Load Kernel
 mov ah, 0x0E
 mov al, 'L'
 xor bx, bx
 int 0x10

 xor ax, ax
 mov ds, ax
 mov dword [cur_lba], HDD_KERNEL_LBA
 mov dword [sec_left], HDD_KERNEL_MAX_SEC
 mov word  [load_seg], 0x2000
 mov dword [dot_cnt], 0

.load_loop:
xor ax, ax
mov ds, ax
cmp dword [sec_left], 0
je .load_done

; ==========================================
; SAFETY CHECK: Prevent 16-bit segment wrap-around!
; ==========================================
mov ax, [load_seg]
cmp ax, 0xF000      ; Safe ceiling before hitting 0xFFFF and wrapping
jb .seg_ok
mov ah, 0x0E
mov al, '!'         ; Print '!' to indicate kernel too large for real-mode buffer
xor bx, bx
int 0x10
jmp disk_error      ; Halt safely instead of triple-faulting
.seg_ok:

; Build DAP dynamically at safe memory 0x0600
 mov word [0x0600], 0x0010     ; Size=16, Res=0
 mov word [0x0602], 1          ; Count=1 sector
 mov word [0x0604], 0          ; Offset=0
 mov ax, [load_seg]
 mov word [0x0606], ax         ; Segment
 mov eax, [cur_lba]
 mov dword [0x0608], eax       ; LBA low
 mov dword [0x060C], 0         ; LBA high
 
 mov si, 0x0600
 mov ah, 0x42
 mov dl, 0x80                  ; Hardcoded HDD
 int 0x13
 jc disk_error
 
 ; Advance pointers
 inc dword [cur_lba]
 dec dword [sec_left]
 
 mov ax, [load_seg]
 add ax, 0x0020                ; 512 bytes / 16 = 0x20 paragraphs
 mov [load_seg], ax
 
 ; Print a dot every 64 sectors (16 dots total)
 inc dword [dot_cnt]
 mov eax, [dot_cnt]
 and eax, 0x3F
 jnz .no_dot
 mov ah, 0x0E
 mov al, '.'
 xor bx, bx
 int 0x10
.no_dot:

jmp .load_loop
.load_done:

mov ah, 0x0E
mov al, 'K'
xor bx, bx
int 0x10

; BRICK 5: VBE
 mov ah, 0x0E
 mov al, 'V'
 xor bx, bx
 int 0x10
 
 xor ax, ax
 mov es, ax
 mov di, 0x7E00
 mov ax, 0x4F01
 mov cx, 0x0101
 int 0x10
 cmp ax, 0x004F
 jne vbe_error
 
 mov ax, 0x4F02
 mov bx, 0x4101
 int 0x10
 cmp ax, 0x004F
 jne vbe_error
 
 ; BRICK 6: Protected Mode & Relocation
 cli
 lgdt [gdt_pointer]
 mov eax, cr0
 or eax, 1
 mov cr0, eax
 jmp CODE_SEG:protected_mode

disk_error:
push ax      ; Save error code (AH)

; Print '!'
 mov ah, 0x0E
 mov al, '!'
 xor bx, bx
 int 0x10
 
 ; Print 'E' (Error)
 mov ah, 0x0E
 mov al, 'E'
 xor bx, bx
 int 0x10
 
 ; Print Error Code
 pop ax
 mov al, ah
 call print_hex8
 
 ; Print 'L' (LBA)
 mov ah, 0x0E
 mov al, 'L'
 xor bx, bx
 int 0x10
 
 ; Print failing LBA
 mov eax, [cur_lba]
 call print_hex32
 
 cli
 hlt
 jmp $

print_hex32:
push eax
push ebx
push ecx
push edx
mov ecx, 8
.hex_loop:
rol eax, 4
mov bl, al
and bl, 0x0F
cmp bl, 10
jb .d
add bl, 'A' - 10
jmp .o
.d:
add bl, '0'
.o:
mov ah, 0x0E
mov al, bl
xor bx, bx
int 0x10
dec ecx
jnz .hex_loop
pop edx
pop ecx
pop ebx
pop eax
ret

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

vbe_error:
mov ah, 0x0E
mov al, '#'
xor bx, bx
int 0x10
cli
hlt
jmp $

cur_lba     dd 0
sec_left    dd 0
load_seg    dw 0
dot_cnt     dd 0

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
mov esp, 0x7C00       ; Temporary stack until kernel sets its own
cld

; Relocate kernel from 0x20000 to 0x100000 (1 MB)
mov esi, 0x20000
mov edi, KERNEL_ENTRY
mov ecx, HDD_KERNEL_MAX_SEC * 512 / 4
rep movsd

; Jump to kernel!
jmp KERNEL_ENTRY