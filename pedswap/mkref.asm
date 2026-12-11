BITS 64
DEFAULT ABS
; pedswap ref cave, called by FruitBasket's NC block on the script thread: rdi = native ctx
; args: [0] entity pointer (a ped in the pool at [0xEB99518]), [1] archetype pointer it must have
; ret: [0],[1] the ped's 16-byte script reference; [2] status: 1 ok, 2 not a ped, 3 other model, 4 no ref, 5 round trip failed
MKREF   equ 0xC962F0        ; (entity, &ref16, 2)
REF2ENT equ 0xACCC70        ; (&ref16) -> entity (the natives' inverse; called with the lock held, as they do)
LOCKFN  equ 0x401050
UNLKFN  equ 0x401000
SLOCK   equ 0xEAB6F10
REFBUF  equ 0xEBC7F90       ; 16 bytes
ORG 0x936BD90
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    and rsp, -16
    mov rbx, [rdi]              ; args
    mov r12, [rdi+8]            ; ret
    xor eax, eax
    mov [r12], rax
    mov [r12+8], rax
    mov qword [r12+0x10], 2
    mov r13, [rbx]              ; entity
    test r13, r13
    jz .out
    mov edi, SLOCK
    mov eax, LOCKFN
    call rax
    mov r14d, 2
    cmp byte [r13+0x30], 3
    jne .unl
    mov r14d, 3
    mov rax, [rbx+8]
    cmp [r13+0x20], rax
    jne .unl
    xor eax, eax
    mov [REFBUF], rax
    mov [REFBUF+8], rax
    mov rdi, r13
    mov esi, REFBUF
    mov edx, 2
    mov eax, MKREF
    call rax
    mov r14d, 4
    mov rax, [REFBUF]
    test rax, rax
    jz .unl
    mov edi, REFBUF
    mov eax, REF2ENT
    call rax
    mov r14d, 5
    cmp rax, r13
    jne .unl
    mov rax, [REFBUF]
    mov [r12], rax
    mov rax, [REFBUF+8]
    mov [r12+8], rax
    mov r14d, 1
.unl:
    mov edi, SLOCK
    mov eax, UNLKFN
    call rax
    mov [r12+0x10], r14
.out:
    lea rsp, [rbp-0x20]
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
