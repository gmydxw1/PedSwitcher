BITS 64
DEFAULT ABS
; pedswap autosave guard: the update method of the game's four save operations (their vtables' +0x10 point here
; instead of at the original; autosave-guard.md). The save queue's pump (0x6974F70) calls the front operation's update;
; a false return keeps the operation queued and retries it next pump ("pending"). While PedSwitcher has a stand-in
; active (GARM) and is alive (GTSC touched within ~2^36 TSC cycles), the cave holds - for at most ~2^34 cycles per arm - every save operation before it
; runs: GHELD climbs, PedSwitcher brings back the real character, clears GARM, and the save then runs from its start
; as normal. Otherwise it jumps to the original update with everything untouched.
%ifndef GUARD_ORG
%define GUARD_ORG 0x936BC20        ; 0x936BC20..0x936BCA0: granted by FruitBasket (docs/internals.md cave map)
%endif
GARM  equ 0xEBC7FC0          ; u32: nonzero = hold save operations
GHELD equ 0xEBC7FC4          ; u32: +1 per held update call
GSEEN equ 0xEBC7FC8          ; u32: +1 per save-operation update call (held or not)
GTSC  equ 0xEBC7FD0          ; u64: PedSwitcher's heartbeat (rdtsc)
GFIRST equ 0xEBC7FD8         ; u64: rdtsc when the current hold began (PedSwitcher zeroes it when arming)
ORG GUARD_ORG
guard:
    lock inc dword [GSEEN]
    cmp dword [GARM], 0
    je .run
    mov rax, [rdi]               ; vtable 0xA5BE0E0 (ops 0xC442F60/F80) on a context other than the game save
    cmp rax, 0xA5BE0E0           ; (0xC442D28): never holds it, it doesn't write who is playing
    jne .hold
    mov eax, [rdi+0x14]          ; its context index into the table at 0xA2D2EE0
    cmp eax, 4
    jae .hold
    mov rax, [0xA2D2EE0 + rax*8]
    cmp rax, 0xC442D28
    jne .run
.hold:
    push rdx
    push rcx
    rdtsc
    shl rdx, 32
    or rax, rdx                  ; rax = now
    mov rcx, rax
    sub rcx, [GTSC]
    shr rcx, 36                  ; heartbeat older than 2^36 cycles (~20-40 s): PedSwitcher is gone, don't hold
    jnz .stale
    mov rcx, [GFIRST]            ; when this hold began (0: now)
    test rcx, rcx
    jnz .have
    mov [GFIRST], rax
    mov rcx, rax
.have:
    sub rax, rcx
    shr rax, 34                  ; held longer than 2^34 cycles (~5-10 s): never hold the game any longer (e.g. it is closing)
    jnz .stale
    pop rcx
    pop rdx
    lock inc dword [GHELD]
    xor eax, eax
    ret
.stale:
    pop rcx
    pop rdx
    mov dword [GARM], 0
.run:
    mov rax, [rdi]
    cmp rax, 0xA5BDFE0           ; autosave
    jne .n1
    mov eax, 0x698FA30
    jmp rax
.n1:
    cmp rax, 0xA5BDFA0           ; slot / manual save
    jne .n2
    mov eax, 0x698EEC0
    jmp rax
.n2:
    cmp rax, 0xA5BE0E0           ; the other two producers
    jne .n3
    mov eax, 0x69907E0
    jmp rax
.n3:
    mov eax, 0x6990C90
    jmp rax
