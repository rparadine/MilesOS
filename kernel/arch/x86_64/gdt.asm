; File: gdt.asm
; Description: Makes the CPU use a new segment table and task state segment.
;
; Future features:
;   - Load the tables on the other CPU cores

bits 64
section .text

; void gdt_load(const struct gdt_pointer *pointer, uint64_t code, uint64_t data)
; The CPU keeps using the old segments until each register is loaded again.
global gdt_load:function
gdt_load:
    lgdt [rdi]

    mov ds, edx
    mov es, edx
    mov ss, edx
    
    ; These do not need a segment. cpu_init gives GS its address afterward.
    xor eax, eax
    mov fs, eax
    mov gs, eax

    ; Only a far jump, call or return can change CS, so "return" to the next line.
    push rsi
    lea rax, [rel .new_code_segment]
    push rax
    retfq
.new_code_segment:
    ret

; void gdt_load_task_state(uint64_t selector)
; The CPU marks the table entry as in use, so this only works once per entry.
global gdt_load_task_state:function
gdt_load_task_state:
    ltr di
    ret
