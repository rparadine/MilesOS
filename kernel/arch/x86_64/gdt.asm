; File: gdt.asm
; Description: Makes the CPU use a new segment table.
;
; Future features:
;   - Tell the CPU where the stacks for serious faults are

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
    
    ; Nothing uses these two yet, so leave them empty.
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
