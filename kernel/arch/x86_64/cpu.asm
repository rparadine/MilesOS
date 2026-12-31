; File: cpu.asm
; Description: Implements the CPU operations declared in cpu.h.
;
; Future features:
;   - Sleep until the next interrupt when there is nothing to do
;   - Load the tables that tell the CPU how to handle interrupts
;   - Read and write CPU control registers

bits 64
section .text

; void cpu_id(uint32_t leaf, uint32_t subleaf, struct cpu_id *result)
global cpu_id:function
cpu_id:
    push rbx ; CPUID overwrites it, but C code expects it to stay the same.
    mov r8, rdx
    mov eax, edi
    mov ecx, esi
    cpuid
    mov [r8], eax
    mov [r8 + 4], ebx
    mov [r8 + 8], ecx
    mov [r8 + 12], edx
    pop rbx
    ret

; void cpu_disable_interrupts(void)
global cpu_disable_interrupts:function
cpu_disable_interrupts:
    cli
    ret

; uint64_t cpu_page_fault_address(void)
global cpu_page_fault_address:function
cpu_page_fault_address:
    mov rax, cr2
    ret

; uint64_t cpu_page_table(void)
global cpu_page_table:function
cpu_page_table:
    mov rax, cr3
    ret

; _Noreturn void cpu_halt_forever(void)
; Halts the CPU forever, even if a wake event occurs.
global cpu_halt_forever:function
cpu_halt_forever:
    cli
.again:
    hlt
    jmp .again
