; File: interrupt.asm
; Description: Saves what the CPU was doing when it is interrupted, then calls the C code in interrupt.c.
;
; Future features:
;   - Switch to the kernel's data when a user program is interrupted

bits 64

VECTOR_COUNT equ 256

extern interrupt_handle

section .text

; void interrupt_load_table(const struct interrupt_table_pointer *pointer)
global interrupt_load_table:function
interrupt_load_table:
    lidt [rdi]
    ret

; The CPU does not say which interrupt it is handling, so each one gets its own
; entry point that saves the number. Only these exceptions come with an error
; code. The others save a 0 instead, so that the stack always looks the same.
; See the Intel SDM Volume 3A, "Exception and Interrupt Vectors", and the AMD
; manual Volume 2 for 29 and 30.
%macro ENTRY_POINT 1
entry_point_%1:
%if %1 != 8 && (%1 < 10 || %1 > 14) && %1 != 17 && %1 != 21 && %1 != 29 && %1 != 30
    push 0
%endif
    push %1
    jmp save_and_handle
%endmacro

%assign vector 0
%rep VECTOR_COUNT
    ENTRY_POINT vector
%assign vector vector + 1
%endrep

; The order has to match struct interrupt_frame, last member first.
save_and_handle:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; C code expects this flag to be clear, but the interrupted code may have set it.
    cld
    mov rdi, rsp
    call interrupt_handle

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16 ; The vector and the error code.
    iretq

section .rodata

; extern const uint64_t interrupt_entry_points[INTERRUPT_COUNT]
global interrupt_entry_points:data
interrupt_entry_points:
%assign vector 0
%rep VECTOR_COUNT
    dq entry_point_ %+ vector
%assign vector vector + 1
%endrep
