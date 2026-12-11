BITS 64
DEFAULT ABS
; pedswap script-id cave, called by FruitBasket's NC block on a script thread: rdi = native ctx {args, ret, ...}
; ret[0] (low dword) = the id of the script this call runs on, read as the game does (0x561A70):
; fs:[0] -> [-0x180] (the running script context) -> [+8] -> u32 [+0x350]. Native calls always run on a script
; thread (the phone cave for NCREQ 1, a PLAYER_PED_ID caller for NCREQ 4), so the context is there.
; Replaces the wardrobe-rebuild cave (rebuild.asm: 0x607AB40 never changed a look) in the last 32 bytes of the range.
ORG 0x936BEE0
    mov rcx, [rdi+8]
    xor eax, eax
    mov rax, [fs:rax]
    mov rax, [rax-0x180]
    mov rax, [rax+8]
    mov eax, [rax+0x350]
    mov [rcx], eax
    ret
