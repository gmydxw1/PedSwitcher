BITS 64
DEFAULT ABS
; pedswap model cave, called by FruitBasket's NC block on the script thread: rdi = native ctx
; args (8-byte slots): [0] the model's 64-bit ID, [1] op: 0 request, 1 loaded?, 2 no longer needed
; ret: [0] op 1: 1 = loaded (else 0)
; REQUEST_MODEL / HAS_MODEL_LOADED / SET_MODEL_AS_NO_LONGER_NEEDED (0x70A8F10 / 0x70A9020 / 0x70A8E00) take a character
; key, look it up in the character table at 0xB550480 and pass the entry's model ID (+0x18) to these three. Most peds
; have no character entry: called with the model ID directly, any ped model streams. Same lock as the natives.
REQUEST equ 0x710BD40       ; (model ID, flags) - the native passes flags 0
LOADED  equ 0x440BBE0       ; (model ID) -> al
RELEASE equ 0x710A770       ; (model ID)
LOCKFN  equ 0x401050
UNLKFN  equ 0x401000
SLOCK   equ 0xEAB6F10
ORG 0
    push rbp
    mov rbp, rsp
    push rbx
    push r12                    ; rsp 16-aligned for the calls
    mov rbx, rdi
    mov edi, SLOCK
    mov eax, LOCKFN
    call rax
    xor r12d, r12d              ; the result
    mov rax, [rbx]
    mov rdi, [rax]              ; model ID
    mov rcx, [rax+8]            ; op
    cmp rcx, 1
    je .loaded
    cmp rcx, 2
    je .release
    xor esi, esi
    mov eax, REQUEST
    call rax
    jmp .out
.loaded:
    mov eax, LOADED
    call rax
    movzx r12d, al
    jmp .out
.release:
    mov eax, RELEASE
    call rax
.out:
    mov rax, [rbx+8]
    mov [rax], r12
    mov edi, SLOCK
    mov eax, UNLKFN
    call rax
    pop r12
    pop rbx
    pop rbp
    ret
