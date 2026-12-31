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

; _Noreturn void interrupt_test(void)
; Every register gets a different value, so that a mix-up in the report shows. RBP
; already has one, and the list of calls needs it.
global interrupt_test:function
interrupt_test:
    push rbp
    mov rbp, rsp
    mov rax, 0x1111111111111111
    mov rbx, 0x2222222222222222
    mov rcx, 0x3333333333333333
    mov rdx, 0x4444444444444444
    mov rsi, 0x5555555555555555
    mov rdi, 0x6666666666666666
    mov r8, 0x8888888888888888
    mov r9, 0x9999999999999999
    mov r10, 0xAAAAAAAAAAAAAAAA
    mov r11, 0xBBBBBBBBBBBBBBBB
    mov r12, 0xCCCCCCCCCCCCCCCC
    mov r13, 0xDDDDDDDDDDDDDDDD
    mov r14, 0xEEEEEEEEEEEEEEEE
    mov r15, 0xFFFFFFFFFFFFFFFF
    ; Nothing is ever kept at this address.
    mov dword [0xBAD000], 1

section .rodata

; extern const uint64_t interrupt_entry_points[INTERRUPT_COUNT]
global interrupt_entry_points:data
interrupt_entry_points:
%assign vector 0
%rep VECTOR_COUNT
    dq entry_point_ %+ vector
%assign vector vector + 1
%endrep
