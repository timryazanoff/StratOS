[BITS 32]
section .text
global context_switch

; void context_switch(uint32_t *old_esp, uint32_t new_esp);
;
;   arg1 = pointer to the outgoing task's ESP slot
;   arg2 = the incoming task's ESP VALUE
;
; Only the cdecl callee-saved registers need preserving. EAX/ECX/EDX are
; caller-saved, so the C compiler already treats them as clobbered.
;
; The incoming stack must be laid out by sched_create_task as:
;   [esp] EDI, ESI, EBX, EBP, entry_point, exit_stub

context_switch:
    push ebp
    push ebx
    push esi
    push edi
    ; 4 pushes (16) + return address (4) = 20
    ; arg1 at [esp + 20], arg2 at [esp + 24]

    mov eax, [esp + 20]     ; outgoing ESP slot
    mov [eax], esp          ; save current stack pointer

    mov eax, [esp + 24]     ; incoming ESP value
    mov esp, eax            ; switch stacks

    pop edi
    pop esi
    pop ebx
    pop ebp
    ret