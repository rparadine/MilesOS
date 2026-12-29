; File: memory.asm
; Description: Implements memcpy, memmove, memset and memcmp, declared in string.h.
; Future features:
;   - Faster copying of large blocks

bits 64
section .text

; void *memcpy(void *to, const void *from, size_t size)
global memcpy:function
memcpy:
    mov rax, rdi
    mov rcx, rdx
    rep movsb
    ret

; void *memmove(void *to, const void *from, size_t size)
global memmove:function
memmove:
    mov rcx, rdi
    sub rcx, rsi
    cmp rcx, rdx            ; unsigned, so this is also true when to < from
    jae memcpy              ; copying forward cannot overwrite unread bytes

    ; "to" starts inside "from", so copy from the end backward.
    mov rax, rdi
.eight_bytes:
    cmp rdx, 8
    jb .one_byte
    sub rdx, 8
    mov rcx, [rsi + rdx]
    mov [rdi + rdx], rcx
    jmp .eight_bytes
.one_byte:
    test rdx, rdx
    jz .done
    dec rdx
    mov cl, [rsi + rdx]
    mov [rdi + rdx], cl
    jmp .one_byte
.done:
    ret

; void *memset(void *to, int value, size_t size)
global memset:function
memset:
    mov r8, rdi
    mov eax, esi
    mov rcx, rdx
    rep stosb
    mov rax, r8
    ret

; int memcmp(const void *a, const void *b, size_t size)
global memcmp:function
memcmp:
    xor ecx, ecx
.next:
    cmp rcx, rdx
    je .equal
    movzx eax, byte [rdi + rcx]
    movzx r8d, byte [rsi + rcx]
    inc rcx
    sub eax, r8d
    jz .next
    ret
.equal:
    xor eax, eax
    ret
