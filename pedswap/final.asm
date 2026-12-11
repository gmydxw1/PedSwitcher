BITS 64
DEFAULT ABS
; pedswap look-finalize cave, called by FruitBasket's NC block on the script thread: rdi = native ctx
; args: [0] outfit staging handle h; ret: [0] = AL of 0x6048470(h, 6, two zeroed 32-byte records by value on the stack)
; (the call Leonida makes at L 0x1AE27-0x1AE4B; the request lands at S+0 / S+8, S = 0xB506570 + 0x80*(h & 0xFFFF))
FINAL equ 0x6048470
ORG 0x936BE80
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    and rsp, -16
    mov rbx, [rdi]
    mov r12, [rdi+8]
    sub rsp, 0x40
    xor eax, eax
    mov [rsp], rax
    mov [rsp+8], rax
    mov [rsp+0x10], rax
    mov [rsp+0x18], rax
    mov [rsp+0x20], rax
    mov [rsp+0x28], rax
    mov [rsp+0x30], rax
    mov [rsp+0x38], rax
    mov edi, [rbx]
    mov esi, 6
    mov eax, FINAL
    call rax
    movzx eax, al
    mov [r12], rax
    lea rsp, [rbp-16]
    pop r12
    pop rbx
    pop rbp
    ret
