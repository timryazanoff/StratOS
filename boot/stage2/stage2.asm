; ============================================================
; StratOS - HDD Stage 2 [SKELETON FOR NEXT SESSION]
; Entered at 0000:8000. Parses FAT32 BPB, loads KERNEL.BIN
; ============================================================
BITS 16
ORG 0x8000

KERNEL_ENTRY        equ 0x100000
KERNEL_MAX_BYTES    equ 512 * 1024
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

    ; 1. Parse FAT32 BPB from 0x7C00 (Left behind by VBR)
    ; Extract BytesPerSec, SecPerClus, ReservedSecs, FatSize, RootCluster
    ; Calculate DataStartLBA
    
    ; 2. Read Root Directory (Cluster 2)
    ; Search for "KERNEL  BIN" (8.3 format)
    
    ; 3. Follow Cluster Chain to load KERNEL.BIN to 0x20000
    
    call enable_a20
    
    ; 4. E820 Memory Map (Stash at 0x10000)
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

    ; 5. VESA VBE 2.0: 640x480x256
    xor ax, ax
    mov es, ax
    mov di, 0x7E00
    mov ax, 0x4F01
    mov cx, 0x0101
    int 0x10
    mov ax, 0x4F02
    mov bx, 0x4101
    int 0x10

    ; 6. Protected Mode & Jump
    cli
    lgdt [gdt_pointer]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp CODE_SEG:protected_mode

; [Insert A20, GDT, and 32-bit Relocation Code from CD Stage 2 here]

boot_drive db 0
; ... BPB Variables ...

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
    mov ds, ax, es, ax, fs, ax, gs, ax, ss, ax
    mov esp, 0x7C00
    cld
    mov esi, 0x20000
    mov edi, KERNEL_ENTRY
    mov ecx, [kern_bytes]
    add ecx, 3
    shr ecx, 2
    rep movsd
    jmp KERNEL_ENTRY