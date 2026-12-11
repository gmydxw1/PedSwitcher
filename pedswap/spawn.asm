BITS 64
DEFAULT ABS
; pedswap spawn cave, called by FruitBasket's NC block on the script thread: rdi = native ctx
; args (8-byte slots): [0] streaming model index (u32), [1] X f32, [2] Y f32, [3] Z f32
; ret: [2] lo u32 = spawn ticket (0 / -1 = failed). The ped is created later by a worker; pedswap then finds it in the pool and asks the ref cave for its reference.
INIT    equ 0xC794E0        ; ped descriptor init
CREATE  equ 0x2EF2290       ; create ped from descriptor -> pool handle
MKREF   equ 0xC962F0        ; (entity, &ref16, 2)
LOCKFN  equ 0x401050
UNLKFN  equ 0x401000
SLOCK   equ 0xEAB6F10
POOL    equ 0xEB99518       ; u64 ped pool
; the ped descriptor (0x170 bytes) lives on this cave's stack at r13 = rsp+0x80: CREATE copies it into its own
; frame (0x2EF25A0) and keeps no pointer to it. (It was at 0xEBC7E00, inside VI-Patch's state block - fixed.)
DESCSZ  equ 0x170
; (0xEBC7F80 is VI-Patch's FOV percent word: not ours)
ORG 0x936BCA0
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp, -16
    sub rsp, 0x80 + DESCSZ         ; [rsp]: by-value args for CREATE; [rsp+0x80]: the descriptor
    lea r13, [rsp+0x80]
    mov r15, rdi
    mov rbx, [r15]                 ; args
    mov rax, [r15+8]               ; clear the result first
    xor ecx, ecx
    mov [rax], rcx
    mov [rax+8], rcx
    mov [rax+0x10], rcx
    mov rdi, r13
    xor eax, eax
    mov ecx, DESCSZ/8
    rep stosq
    mov rdi, r13
    mov eax, INIT
    call rax
    mov word [r13], 5
    mov dword [r13+4], 0
    mov word [r13+8], 0x21
    mov eax, [rbx]
    mov [r13+0xc], eax
    mov eax, [rbx+8]
    mov [r13+0x40], eax
    mov eax, [rbx+0x10]
    mov [r13+0x44], eax
    mov eax, [rbx+0x18]
    mov [r13+0x48], eax
    mov dword [r13+0x4c], 0
    mov dword [r13+0x60], 0x01010100
    mov byte [r13+0x64], 0
    mov byte [r13+0x6d], 1
    mov rdi, rsp                   ; 0x80 zero bytes of by-value arguments at [rsp]
    xor eax, eax
    mov ecx, 0x10
    rep stosq
    mov rdi, r13
    mov esi, 1
    mov eax, CREATE
    call rax
    mov r12d, eax
    mov rax, [r15+8]
    mov [rax+0x10], r12d
.out:
    lea rsp, [rbp-0x28]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret
