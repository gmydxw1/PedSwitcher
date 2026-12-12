// Game access shared by the phone app and the standalone diagnostics.
// Keep the standalone entry point read-only. It has no save or look recovery worker.
#include <math.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <time.h>
#include <unistd.h>
#include "spawn.h" /* the earlier cave image, accepted as already present */
#include "cave.h"
#include "final.h" /* look-finalize cave right after it */
#ifdef PEDCORE_LIB
#include <fbcode.h> /* use the same SDK as the phone client */
#else
#include "fb/fbcode.h"
#endif

/* FruitBasket's control block holds the native-call (NC) block: its address is in phoned/ctl (fb_ctl, fb/fbcode.h).
 * FruitBasket 0.2.3 moved it: 0.2.2 and older had it at 0xE7C2000, which is the game's own memory (FruitBasket issue #8),
 * so with no phoned/ctl (an older FruitBasket) pedswap makes no native calls at all. */
static uint64_t g_ctl;
static uint64_t ctl(void) { if (!g_ctl) g_ctl = fb_ctl(); return g_ctl; }
#define NCREQ (ctl() + FB_NC_REQ)
#define NCARGC (ctl() + FB_NC_ARGC)
#define NCFN (ctl() + FB_NC_FN)
#define NCRET (ctl() + FB_NC_RET)
#define FB_NCARGS (ctl() + FB_NC_ARGS)
#define AIDX (ctl() + 0xf2c) /* phoned call-ring index: climbs whenever the NT cave runs */
#define NTCAVE 0x9369B00ull
#define CAVE 0x936BCA0ull
#define CAVE_END 0x936BF00ull
#define REG 0xE961800ull /* streaming registry: +4 u32 bucket count, buckets of 0x58 from +0 */

#define H_REQUEST 0x70A8F10ull
#define H_RESIDENT 0x70A9020ull
#define H_RELEASE 0x70A8E00ull
#define H_PLAYERPED 0x707C1D0ull
#define H_HEADING 0x6F5EAF0ull
#define ZACH32 0xE39D5458ull /* joaat("zach"): the character-table key the model natives take (Astra, modelid.md) */
#define ZACH64 0x045AC109D9567A91ull

static FILE *g;
static pid_t pid;
static uint64_t game_start;
#define LOG(...) (fprintf(g, __VA_ARGS__), fflush(g))

static pid_t find(void) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0)) return -1;
    sz += 16 * sizeof(struct kinfo_proc);
    uint8_t *buf = malloc(sz);
    pid_t f = -1;
    if (buf && !sysctl(mib, 4, buf, &sz, NULL, 0))
        for (uint8_t *p = buf; p + sizeof(struct kinfo_proc) <= buf + sz;) {
            struct kinfo_proc *k = (struct kinfo_proc *)p;
            if (k->ki_structsize <= 0) break;
            p += k->ki_structsize;
            if (k->ki_pid > 0 && !strcmp(k->ki_comm, "eboot.bin")) { static pid_t seen; if (g && k->ki_pid != seen) { seen = k->ki_pid; LOG("eboot.bin pid %d (stat %d)\n", (int)k->ki_pid, (int)k->ki_stat); } if (k->ki_stat == 5 || (k->ki_flag & 0x2000)) { static pid_t ex; if (g && k->ki_pid != ex) { ex = k->ki_pid; LOG("eboot.bin pid %d is exiting: hands off\n", (int)k->ki_pid); } continue; }   /* zombie / P_WEXIT: never touch a closing game */
                f = k->ki_pid;
                game_start = (uint64_t)k->ki_start.tv_sec * 1000000 + k->ki_start.tv_usec; }
        }
    free(buf);
    return f;
}
static int rd(uint64_t a, void *b, size_t n) { return kernel_proc_copyout(pid, (intptr_t)a, b, n); }
static int wr(uint64_t a, const void *b, size_t n) {
    uint8_t back[1024];
    if (n > sizeof back) return -1;
    for (int k = 0; k < 2; k++) {
        int r = k == 0 ? kernel_proc_copyin(pid, b, (intptr_t)a, n) : mdbg_copyin(pid, b, (intptr_t)a, n);
        if (r == 0 && rd(a, back, n) == 0 && !memcmp(back, b, n)) return 0;
    }
    return -1;
}
/* code pages: read/write the physical page through the kernel's direct map, found by walking the game's own page
 * tables - never a protection change (a moment without X on the shared cave page kills every thread in it) */
static void msleep(int ms) { struct timespec t = {ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&t, NULL); }

/* one native call on the script thread; ret gets NCRET's 3 slots. 0 = done */
static int nc(const char *name, uint64_t fn, int argc, const uint64_t *args, uint64_t ret[3]) {
    if (!ctl()) { LOG("%s: no native calls without FruitBasket 0.2.3 or newer (no %s)\n", name, FB_CTL_FILE); return -1; }
    uint32_t st = 0;
    for (int i = 0; i < 300; i++) {
        if (rd(NCREQ, &st, 4)) return -1;
        if (st == 0 || st == 3) break;
        msleep(10);
    }
    if (st != 0 && st != 3) { LOG("%s: NC block busy (%u)\n", name, st); return -1; }
    uint64_t a[16] = {0};
    if (argc) memcpy(a, args, argc * 8);
    uint32_t c = argc;
    uint64_t z[3] = {0};
    if (wr(FB_NCARGS, a, sizeof a) || wr(NCARGC, &c, 4) || wr(NCFN, &fn, 8) || wr(NCRET, z, sizeof z)) { LOG("%s: write failed\n", name); return -1; }
    uint32_t a0 = 0, a1 = 0, req = 1;
    rd(AIDX, &a0, 4);
    st = req; /* the trigger: one write, no read-back (the cave may already have moved it on to 2 or 3) */
    if (kernel_proc_copyin(pid, &st, (intptr_t)NCREQ, 4) && mdbg_copyin(pid, &st, (intptr_t)NCREQ, 4)) { LOG("%s: NCREQ write failed\n", name); return -1; }
    for (int i = 0; i < 2000; i++) { /* 20 s: after a mid-game hot-swap the NT site has been seen to run only every few seconds */
        msleep(10);
        if (rd(NCREQ, &st, 4)) return -1;
        if (st == 3) {
            if (rd(NCRET, ret, 24)) { LOG("%s: result unreadable\n", name); return -1; }
            rd(AIDX, &a1, 4);
            if (i > 20) LOG("%s: served after %d ms (AIDX %#x -> %#x)\n", name, (i + 1) * 10, a0, a1);
            LOG("%s -> %016llx %016llx %016llx\n", name, (unsigned long long)ret[0], (unsigned long long)ret[1], (unsigned long long)ret[2]);
            return 0;
        }
    }
    rd(AIDX, &a1, 4);
    LOG("%s: no answer in 20 s (state %u; cave ran %u times meanwhile, AIDX %#x -> %#x)\n", name, st, a1 - a0, a0, a1);
    if (st == req) { uint32_t zero = 0; wr(NCREQ, &zero, 4); }
    return -1;
}
/* streaming index of a 64-bit model ID, as the game's own lookups compute it */
static int model_index(uint64_t id, uint32_t *out) {
    uint32_t cnt;
    if (rd(REG + 4, &cnt, 4) || !cnt) return -1;
    uint64_t b = REG + 0x58 * (id % cnt);
    uint32_t n;
    uint64_t keys, vals;
    if (rd(b + 0xc, &n, 4) || rd(b + 0x10, &keys, 8) || rd(b + 0x20, &vals, 8) || !n || n > 4096) return -1;
    for (uint32_t i = 0; i < n; i++) {
        uint64_t k;
        if (rd(keys + 8ull * i, &k, 8)) return -1;
        if (k == id) return rd(vals + 4ull * i, out, 4);
    }
    return -1;
}
static float f32(uint64_t v) { float f; uint32_t u = (uint32_t)v; memcpy(&f, &u, 4); return f; }
static uint64_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

/* read-only: look 32-bit keys up in the model table at [0xB550480] the way 0x70A8CE0 does (no native call) */
static int tbl_find(uint32_t key, uint64_t *val) {
    uint64_t t;
    if (rd(0xB550480ull, &t, 8) || !t) return -2;
    uint32_t ng; uint64_t grp;
    if (rd(t, &ng, 4) || rd(t + 8, &grp, 8) || !ng) return -3;
    uint32_t mask = ng - 1, gi = (key >> 7) & mask;
    for (uint32_t step = 0; step <= ng; step++, gi = (gi + 1) & mask) {
        uint8_t ctl[16];
        if (rd(grp + 0x1310ull * gi, ctl, 16)) return -4;
        int empty = 0;
        for (int k = 0; k < 16; k++) {
            if (ctl[k] == (key & 0x7f)) {
                uint32_t kk;
                uint64_t e = grp + 0x1310ull * gi + 0x10 + 0x130ull * k;
                if (rd(e, &kk, 4)) return -5;
                if (kk == key) { rd(e + 8, val, 8); return 0; }
            }
            if (ctl[k] & 0x80) empty = 1;
        }
        if (empty) return -1;
    }
    return -1;
}
/* read-only: the ped pool around a handle from the last spawn */
static int do_pool(void) {
    uint32_t H = 0x46018f;
    FILE *a = fopen("/data/pedswap/arg", "r");
    if (a) { if (fscanf(a, "%x", &H) != 1) H = 0x46018f; fclose(a); }
    uint64_t p;
    if (rd(0xEB99518ull, &p, 8) || !p) { LOG("pool pointer unreadable/0\n"); return 1; }
    uint64_t hdr[8];
    rd(p, hdr, sizeof hdr);
    LOG("pool %#llx: %016llx %016llx %016llx %016llx %016llx %016llx\n", (unsigned long long)p, (unsigned long long)hdr[0], (unsigned long long)hdr[1], (unsigned long long)hdr[2], (unsigned long long)hdr[3], (unsigned long long)hdr[4], (unsigned long long)hdr[5]);
    uint32_t cnt = (uint32_t)(hdr[1] >> 32), stride = (uint32_t)hdr[1], i = H & 0x1FFFF;
    LOG("handle %#x: index %u, count(+0xC) %u, stride(+8) %#x\n", H, i, cnt, stride);
    if (stride && stride < 0x10000 && i < 0x20000) {
        uint64_t e = hdr[0] + (uint64_t)i * stride;
        uint32_t w[48];
        if (!rd(e, w, sizeof w)) {
            for (int k = 0; k < 48; k += 8)
                LOG("  e+%03x: %08x %08x %08x %08x %08x %08x %08x %08x\n", k * 4, w[k], w[k+1], w[k+2], w[k+3], w[k+4], w[k+5], w[k+6], w[k+7]);
        } else LOG("  entry %#llx unreadable\n", (unsigned long long)e);
    }
    /* every slot whose u32 at any offset equals H, and AIDX through the process vs through the page tables */
    if (stride && stride <= 0x400 && cnt && cnt <= 0x20000) {
        uint8_t *all = malloc((size_t)cnt * stride);
        if (all && !rd(hdr[0], all, (size_t)cnt * stride)) {
            int hits = 0, used = 0;
            for (uint32_t j = 0; j < cnt; j++) {
                uint32_t v; memcpy(&v, all + (size_t)j * stride + 0x9c, 4);
                if (v) used++;
                for (uint32_t o = 0; o + 4 <= stride; o += 4) {
                    memcpy(&v, all + (size_t)j * stride + o, 4);
                    if (v == H || (v & 0xFFFFFF) == (H & 0xFFFFFF)) { LOG("  slot %u +%#x = %08x\n", j, o, v); hits++; }
                }
            }
            LOG("  %d hits; %d slots with a nonzero +0x9c\n", hits, used);
            for (uint32_t j = 0, k = 0; j < cnt && k < 12; j++) { uint32_t v; memcpy(&v, all + (size_t)j * stride + 0x9c, 4); if (v) { LOG("  slot %u +0x9c %08x\n", j, v); k++; } }
            uint32_t mx = 0; for (uint32_t j = 0; j < cnt; j++) { uint32_t v; memcpy(&v, all + (size_t)j * stride + 0x9c, 4); if (v) mx = j; } LOG("  last used slot %u\n", mx);
        } else LOG("  pool array unreadable\n");
        free(all);
    }
    {
        uint32_t w2[48] = {0};
        uint64_t e = hdr[0] + (uint64_t)i * stride;
        int r2 = rd(e, w2, sizeof w2);
        LOG("  slot %u (rc %d): +0x30 %08x +0x9c %08x +0 %08x%08x\n", i, r2, w2[12], w2[39], w2[1], w2[0]);
        uint32_t f = 0, need = 0; uint64_t fl = hdr[4];
        rd(fl + 4ull * i, &f, 4); need = (uint32_t)hdr[5];
        LOG("  active flags[%u] %08x, need %08x\n", i, f, need);
    }
    return 0;
}
static int do_tprobe(void) {
    uint64_t tb; uint32_t ng = 0;
    rd(0xB550480ull, &tb, 8); if (tb) rd(tb, &ng, 4);
    LOG("model table %#llx groups %u\n", (unsigned long long)tb, ng);
    const uint32_t keys[] = {0x2FE5AF54u, 0x257E5BACu, 0xE472001Fu, 0xE39D5458u, 0x33BC13BFu, 0xE472B687u};
    const char *nm[] = {"lucia", "jason", "e472001f", "zach", "cs_zach (old)", "lucia old"};
    for (int i = 0; i < 6; i++) { uint64_t v = 0; int r = tbl_find(keys[i], &v); LOG("%-14s %08x -> %d %#llx\n", nm[i], keys[i], r, (unsigned long long)v); }
    /* every occupied key whose top 16 bits match Lucia's or Zach's name hash, with its +0x18 value */
    uint64_t grp; rd(tb + 8, &grp, 8);
    int total = 0;
    for (uint32_t gi = 0; gi < ng; gi++) {
        uint8_t blk[0x1310];
        if (rd(grp + 0x1310ull * gi, blk, sizeof blk)) break;
        for (int k = 0; k < 16; k++) {
            if (blk[k] & 0x80) continue;
            total++;
            uint32_t kk; uint64_t v; memcpy(&kk, blk + 0x10 + 0x130 * k, 4); memcpy(&v, blk + 0x10 + 0x130 * k + 8, 8);
            if (v == 0x045AC109D9567A91ull || v == 0x6B13B6B43F959856ull)
                LOG("  match key %08x -> %#llx (group %u slot %d)\n", kk, (unsigned long long)v, gi, k);
        }
    }
    LOG("  %d keys in the table\n", total);
    return 0;
}
static int do_probe(void) {
    const uint64_t ids[] = {0x2FE5AF54ull, 0x257E5BACull, ZACH32, 0x33BC13BFull};
    const char *nm[] = {"lucia", "jason", "zach", "cs_zach (old)"};
    uint64_t r[3];
    for (int i = 0; i < 4; i++) {
        uint64_t m = ids[i];
        LOG("[%s %#llx]\n", nm[i], (unsigned long long)m);
        nc("  resident 9020", H_RESIDENT, 1, &m, r);
        nc("  valid 8CE0", 0x70A8CE0ull, 1, &m, r);
    }
    uint64_t o[3];
    nc("PLAYER_PED_ID", H_PLAYERPED, 0, NULL, o);
    return 0;
}
/* the archetype pointer for a streaming registry value (game 0x747D60) */
static uint64_t archetype(uint32_t value) {
    uint32_t j = value & 0x3FFFFF, stride = 0;
    if (j == 0x3FFFFF) return 0;
    uint64_t bits_p = 0, base = 0;
    uint8_t b = 0;
    if (rd(0xEB58078ull, &bits_p, 8) || rd(bits_p + (j >> 3), &b, 1) || !(b & (1u << (j & 7)))) return 0;
    if (rd(0xEB58058ull, &base, 8) || rd(0xEB58060ull, &stride, 4)) return 0;
    uint64_t A = 0;
    rd(base + (uint64_t)j * stride, &A, 8);
    return A;
}
/* cave placement. Each cave is position-independent, so it can live anywhere the host gives it. When FruitBasket's
   phone_code_alloc ships, cave_place asks it per tag; until then the caves keep their fixed spots. */
static uint64_t g_cave = CAVE, g_final_cave = FINAL_CAVE;   /* spawn+mkref image, finalize */
#define G_MKREF (g_cave + (MKREF_CAVE - CAVE))
/* where a cave goes: a block from phoned's code space (same tag, same game -> same block), remembered per game.
   phoned also writes it: this app never writes game code itself (FruitBasket 0.2.0: fb_code_alloc + fb_code_write).
   No phoned, or one without them: no cave (the old fixed spots in the eboot's padding are gone). `fixed` is unused. */
static struct { const char *tag; int pid; uint64_t at; int ok; } g_place[8];
static uint64_t cave_place(const char *tag, unsigned len, uint64_t fixed) {
    int k; (void)fixed;
    for (k = 0; k < 8 && g_place[k].tag; k++) if (!strcmp(g_place[k].tag, tag)) break;
    if (k == 8) return 0;
    if (g_place[k].tag && g_place[k].pid == pid && g_place[k].at) return g_place[k].at;
    int st = 0; uint64_t at = fb_code_alloc(tag, len, 0, &st);
    if (at) LOG("%s: code block %#llx from phoned\n", tag, (unsigned long long)at);
    else LOG("%s: no code block (%s)\n", tag, fb_code_err(st));
    g_place[k].tag = tag; g_place[k].pid = pid; g_place[k].at = at; g_place[k].ok = 0;
    return at;
}
/* phoned writes bin into the block at `at` (it takes only ud2 fill, its own last write, the same bytes, or `old`: an
   earlier image of ours, same length). Once written in this game, later calls cost nothing. */
static int cave_put(const char *what, uint64_t at, const uint8_t *bin, unsigned len, const uint8_t *old, unsigned oldlen) {
    int k;
    if (!at) { LOG("%s cave: no place\n", what); return 1; }
    for (k = 0; k < 8 && g_place[k].tag; k++) if (g_place[k].at == at && g_place[k].pid == pid) break;
    if (k == 8 || !g_place[k].tag) { LOG("%s cave: %#llx isn't a block from phoned\n", what, (unsigned long long)at); return 1; }
    if (g_place[k].ok) return 0;
    int st = fb_code_write(g_place[k].tag, 0, bin, len, old && oldlen == len ? old : NULL);
    if (st == PH_CODE_BUSY && old && oldlen == len) st = fb_code_write(g_place[k].tag, 0, bin, len, NULL);
    if (st != PH_CODE_OK) {
        LOG("%s cave at %#llx: %s (%s)\n", what, (unsigned long long)at, st == PH_CODE_OLDHOST || st == PH_CODE_NOHOST ? "phoned can't write code - needs FruitBasket 0.2.0" : "phoned refused the write", fb_code_err(st));
        return 1;
    }
    g_place[k].ok = 1;
    LOG("%s cave at %#llx: written by phoned (%u bytes)\n", what, (unsigned long long)at, len);
    return 0;
}
static int ensure_cave(void) {
    g_cave = cave_place("ps.spawn2", cave_bin_len, CAVE);
    return cave_put("spawn", g_cave, cave_bin, cave_bin_len, spawn_bin, spawn_bin_len);
}
/* read-only: a ped's character key the way 0x707C8D0 computes it (0 = none); *xo = the per-ped link object */
static uint32_t ped_key(uint64_t ent, uint64_t *xo, uint32_t *vo) {
    uint32_t H = 0, st = 0; uint64_t arr = 0, comp = 0, base = 0, mul = 0;
    *xo = 0; *vo = 0;
    if (rd(ent + 0x9c, &H, 4) || (H & 0x3e0000) != 0x60000) return 0;
    rd(0xE0ECE4Cull, &st, 4); rd(0xE0ECE58ull, &arr, 8);
    uint16_t c = 0xffff;
    rd(arr + 2ull * ((H & 0x1ffff) * st + 0x30), &c, 2);
    if (c == 0xffff) return 0;
    rd(0xE0ECE68ull, &comp, 8); rd(comp + 0x308, &mul, 8); rd(comp + 0x300, &base, 8);
    uint64_t X = c * mul + base; *xo = X;
    uint32_t v = 0; rd(X + 0x48, &v, 4); *vo = v;
    if (v == 0x1ffff) return 0;
    uint64_t P = 0, pb = 0, pf = 0; uint32_t pst = 0, pm = 0, fl = 0;
    rd(0xD0360E8ull, &P, 8); rd(P, &pb, 8); rd(P + 8, &pst, 4); rd(P + 0x20, &pf, 8); rd(P + 0x28, &pm, 4);
    uint32_t i = v & 0x1ffff;
    rd(pf + 4ull * i, &fl, 4);
    if ((fl ^ v) > 0x1ffff || (fl & pm) != pm) return 0;
    uint64_t rec = 0; int32_t key = 0;
    rd(pb + (uint64_t)i * pst + 0x50, &rec, 8); rd(rec, &key, 4);
    return (uint32_t)key;
}
static int do_keys(void) {
    uint64_t pl = 0, X; uint32_t v;
    rd(0xE0DBCB0ull, &pl, 8);
    uint32_t k = ped_key(pl, &X, &v);
    LOG("player %#llx: key %#x (link %#llx, +0x48 %#x)\n", (unsigned long long)pl, k, (unsigned long long)X, v);
    uint64_t p, hdr[6];
    if (rd(0xEB99518ull, &p, 8) || rd(p, hdr, sizeof hdr)) return 1;
    uint32_t stride = (uint32_t)hdr[1], cnt = (uint32_t)(hdr[1] >> 32);
    for (uint32_t i = 0; i < cnt && i < 0x2000; i++) {
        uint64_t e = hdr[0] + (uint64_t)i * stride; uint8_t t = 0;
        rd(e + 0x30, &t, 1);
        if (t != 3) continue;
        uint32_t kk = ped_key(e, &X, &v);
        if (kk || v) LOG("  ped slot %u %#llx: key %#x (+0x48 %#x)%s\n", i, (unsigned long long)e, kk, v, e == pl ? " <- player" : "");
    }
    return 0;
}
/* read-only: dump phone/player state to /data/pedswap/snap-<n>.bin for diffing (phone open as proper vs NPC phone) */
static void dumpreg(FILE *f, const char *nm, uint64_t a, uint32_t n) {
    uint8_t *b = calloc(1, n);
    int r = b ? rd(a, b, n) : -1;
    uint32_t hdr[4] = {0x534e4150, n, (uint32_t)a, (uint32_t)(a >> 32)};
    char name[16] = {0}; strncpy(name, nm, 15);
    fwrite(hdr, 4, 4, f); fwrite(name, 1, 16, f); fwrite(b ? b : (uint8_t *)hdr, 1, b ? n : 0, f);
    LOG("  %-10s %#llx +%#x rc %d\n", nm, (unsigned long long)a, n, r);
    free(b);
}
static int do_snap(void) {
    char path[64];
    int n = 0;
    for (n = 1; n < 100; n++) { snprintf(path, sizeof path, "/data/pedswap/snap-%d.bin", n); FILE *t = fopen(path, "rb"); if (!t) break; fclose(t); }
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    LOG("snapshot %s\n", path);
    uint64_t pl = 0, gobj = 0, X = 0; uint32_t goff = 0, v = 0;
    rd(0xE0DBCB0ull, &pl, 8);
    if (ctl()) { rd(ctl() + 0x708, &gobj, 8); rd(ctl() + 0x710, &goff, 4); }   /* phoned's GOBJ / GOFF */
    LOG("  player %#llx key %#x, GOBJ %#llx GOFF %#x\n", (unsigned long long)pl, ped_key(pl, &X, &v), (unsigned long long)gobj, goff);
    dumpreg(f, "player", pl, 0x3000);
    { uint64_t pp = 0, hh[2] = {0, 0}; char nm[16];
      rd(0xEB99518ull, &pp, 8); if (pp) rd(pp, hh, sizeof hh);
      for (int i = 0; i < 2 && hh[0]; i++) { uint64_t e = hh[0] + (uint64_t)i * (uint32_t)hh[1];
        LOG("  pool slot %d %#llx key %#x arch %#llx\n", i, (unsigned long long)e, ped_key(e, &X, &v), 0ull);
        snprintf(nm, sizeof nm, "slot%d", i); dumpreg(f, nm, e, 0x3000); } }
    if (gobj) dumpreg(f, "gobj", gobj, 0x400);
    if (gobj) { uint64_t lst = 0; rd(gobj + goff + 8, &lst, 8); if (lst) dumpreg(f, "homelist", lst, 0x200); }
    if (ctl()) dumpreg(f, "fbblock", ctl() + 0x600, 0xA00);
    dumpreg(f, "globals1", 0xE0DB000ull, 0x2000);
    dumpreg(f, "globals2", 0xC71F000ull, 0x1000);
    uint64_t sw = 0; rd(0xC71F340ull, &sw, 8); if (sw) dumpreg(f, "switchmgr", sw, 0x400);
    fclose(f);
    return 0;
}
/* read-only: every component of the player and the two protagonist pool slots, dumped (0x400 each) */
static int do_comps(void) {
    char path[64]; int n;
    for (n = 1; n < 100; n++) { snprintf(path, sizeof path, "/data/pedswap/comps-%d.bin", n); FILE *t = fopen(path, "rb"); if (!t) break; fclose(t); }
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    uint32_t st = 0; uint64_t arr = 0, comp = 0, pl = 0, pp = 0, hh[2] = {0, 0};
    rd(0xE0ECE4Cull, &st, 4); rd(0xE0ECE58ull, &arr, 8); rd(0xE0ECE68ull, &comp, 8);
    rd(0xE0DBCB0ull, &pl, 8); rd(0xEB99518ull, &pp, 8); if (pp) rd(pp, hh, sizeof hh);
    LOG("components %s: %u slots per handle, table %#llx\n", path, st, (unsigned long long)comp);
    uint64_t es[3] = {pl, hh[0], hh[0] + (uint32_t)hh[1]};
    const char *en[3] = {"player", "slot0", "slot1"};
    for (int k = 0; k < 3; k++) {
        uint32_t H = 0; uint64_t X; uint32_t v;
        if (rd(es[k] + 0x9c, &H, 4) || (H & 0x3e0000) != 0x60000) { LOG("  %s: no handle\n", en[k]); continue; }
        uint64_t a = 0;
        rd(es[k] + 0x20, &a, 8);
        LOG("  %s %#llx H %#x key %#x arch %#llx\n", en[k], (unsigned long long)es[k], H, ped_key(es[k], &X, &v), (unsigned long long)a);
        for (uint32_t sl = 0; sl < st && sl < 256; sl++) {
            uint16_t c = 0xffff;
            rd(arr + 2ull * ((H & 0x1ffff) * st + sl), &c, 2);
            if (c == 0xffff) continue;
            uint64_t base = 0, mul = 0;
            rd(comp + 0x10ull * sl, &base, 8); rd(comp + 0x10ull * sl + 8, &mul, 8);
            uint64_t obj = c * mul + base;
            char nm[16]; snprintf(nm, sizeof nm, "%c%02x:%04x", "pab"[k], sl, c);
            LOG("    slot %#04x idx %#06x size %#llx obj %#llx\n", sl, c, (unsigned long long)mul, (unsigned long long)obj);
            dumpreg(f, nm, obj, mul && mul < 0x12000 ? (uint32_t)mul : 0x400);
        }
    }
    fclose(f);
    return 0;
}
/* read-only: decode slot 07 (outfit: layer requests and worn pieces) of a ped (headswap.md) */
static const char *cat_name(uint32_t c) {
    switch (c) {
    case 0x378AD10C: return "Heads"; case 0x864B03AE: return "HairStyle"; case 0x83BC550A: return "HairColour";
    case 0x7C50AD43: return "Brows"; case 0xBC5D1108: return "BrowsColour"; case 0x44D2709F: return "Beard";
    case 0x435C1AA9: return "BeardColour"; case 0xEA24B45E: return "Eyes"; case 0x83A664E7: return "Lashes";
    case 0xBB5A1E47: return "LashesColour"; case 0x96EDAE5C: return "Teeth"; case 0x84533F51: return "Head";
    }
    return "";
}
static int do_look(void);
static void look_of(const char *nm, uint64_t e) {
    uint32_t H = 0, st = 0; uint64_t arr = 0, comp = 0;
    if (rd(e + 0x9c, &H, 4) || (H & 0x3e0000) != 0x60000) { LOG("%s: no handle\n", nm); return; }
    rd(0xE0ECE4Cull, &st, 4); rd(0xE0ECE58ull, &arr, 8); rd(0xE0ECE68ull, &comp, 8);
    uint16_t c = 0xffff; rd(arr + 2ull * ((H & 0x1ffff) * st + 7), &c, 2);
    if (c == 0xffff) { LOG("%s: no slot 07\n", nm); return; }
    uint64_t base = 0, mul = 0; rd(comp + 0x70, &base, 8); rd(comp + 0x78, &mul, 8);
    uint64_t C = c * mul + base, X; uint32_t v, nl = 0, np = 0; uint64_t lp = 0;
    rd(C + 0x154, &nl, 4); rd(C + 0x158, &lp, 8); rd(C + 0x160, &np, 4);
    LOG("%s %#llx key %#x slot07 %#llx: %u layers, %u pieces\n", nm, (unsigned long long)e, ped_key(e, &X, &v), (unsigned long long)C, nl, np);
    for (uint32_t i = 0; i < nl && i < 8; i++) {
        uint64_t L = 0, K = 0; uint32_t T = 0;
        rd(lp + 8ull * i, &L, 8); if (!L) continue;
        rd(L + 0x3e0, &K, 8); rd(L + 0x3e8, &T, 4);
        LOG("  layer %u %#llx request K %#018llx T %#010x\n", i, (unsigned long long)L, (unsigned long long)K, T);
    }
    for (uint32_t i = 0; i < np && i < 128; i++) {
        uint64_t pg = 0, r0 = 0, r1 = 0, pr = 0, pair = 0; uint32_t cat = 0; uint8_t ext[0x14] = {0};
        rd(C + 0x168 + 8ull * (i / 3), &pg, 8); if (!pg) continue;
        uint64_t row = pg + 0x28ull * (i % 3);
        rd(row, &r0, 8); rd(row + 8, &r1, 8);
        if (r0) rd(r0 + 0x54, &cat, 4);
        if (r1) { rd(r1, &pair, 8); rd(r1, ext, sizeof ext); } (void)pr;
        LOG("  piece %2u cat %08x %-12s item %08x variant %08x ext %08x %08x %08x\n", i, cat, cat_name(cat), (uint32_t)pair, (uint32_t)(pair >> 32),
            *(uint32_t *)(ext + 8), *(uint32_t *)(ext + 12), *(uint32_t *)(ext + 16));
    }
    uint32_t H2 = 0, np2 = 0; rd(e + 0x9c, &H2, 4); rd(C + 0x160, &np2, 4);
    if (H2 != H || np2 != np) LOG("  (changed while reading: H %#x pieces %u)\n", H2, np2);
}
static int ensure_final(void) {
    g_final_cave = cave_place("ps.finalize", final_bin_len, FINAL_CAVE);
    return cave_put("finalize", g_final_cave, final_bin, final_bin_len, NULL, 0);
}
/* read-only: every active ped with Zach's model, with its distance from the player */
static int do_zachs(void) {
    uint32_t idx; if (model_index(ZACH64, &idx)) return 1;
    uint64_t A = archetype(idx), p, hdr[6], pl = 0;
    rd(0xE0DBCB0ull, &pl, 8);
    if (rd(0xEB99518ull, &p, 8) || !p || rd(p, hdr, sizeof hdr)) return 1;
    uint32_t stride = (uint32_t)hdr[1], cnt = (uint32_t)(hdr[1] >> 32), mask = (uint32_t)hdr[5];
    float me[3]; int16_t mc[2]; rd(pl + 0x70, me, 12); rd(pl + 0x7c, mc, 4); me[0] += 32.0f * mc[0]; me[1] += 32.0f * mc[1];
    int n = 0;
    for (uint32_t i = 0; i < cnt && i < 0x2000; i++) {
        uint64_t e = hdr[0] + (uint64_t)i * stride, a = 0; uint32_t fl = 0; uint8_t t = 0;
        rd(hdr[4] + 4ull * i, &fl, 4);
        if ((fl & mask) != mask || rd(e + 0x30, &t, 1) || t != 3 || rd(e + 0x20, &a, 8) || a != A) continue;
        float q[3]; int16_t c[2]; uint8_t vis = 0; rd(e + 0x70, q, 12); rd(e + 0x7c, c, 4); rd(e + 0x34, &vis, 1);
        q[0] += 32.0f * c[0]; q[1] += 32.0f * c[1];
        float dx = q[0] - me[0], dy = q[1] - me[1];
        LOG("  Zach slot %u %#llx%s %.1f m away, visible %d\n", i, (unsigned long long)e, e == pl ? " (player)" : "", (double)sqrtf(dx * dx + dy * dy), vis & 1);
        n++;
    }
    LOG("%d Zachs\n", n);
    return 0;
}
static int do_look(void) {
    uint64_t pl = 0, pp = 0, hh[2] = {0, 0};
    rd(0xE0DBCB0ull, &pl, 8); rd(0xEB99518ull, &pp, 8); if (pp) rd(pp, hh, sizeof hh);
    look_of("player", pl);
    if (hh[0]) { look_of("slot0", hh[0]); look_of("slot1", hh[0] + (uint32_t)hh[1]); }
    return 0;
}
static int do_key(void) {
    uint64_t z = 0, r[3];
    if (nc("character key", 0x707C8D0ull, 1, &z, r)) return 1;
    LOG("current player's character key %#llx (Jason 0x257e5bac, Lucia 0x2fe5af54)\n", (unsigned long long)(uint32_t)r[0]);
    uint64_t pl = 0; uint32_t h = 0;
    rd(0xE0DBCB0ull, &pl, 8); rd(pl + 0x9c, &h, 4);
    LOG("player entity %#llx handle %#x\n", (unsigned long long)pl, h);
    return 0;
}
#ifndef PEDCORE_LIB /* the app (../pedswap-app) includes this file for its functions */
int main(void) {
    mkdir("/data/pedswap", 0777);
    g = fopen("/data/pedswap/pedswap.log", "a");
    if (!g) return 1;
    char cmd[16] = "";
    FILE *c = fopen("/data/pedswap/cmd", "r");
    if (c) { fscanf(c, "%15s", cmd); fclose(c); }
    time_t t = time(NULL);
    LOG("---- pedswap %s at %s", cmd, ctime(&t));
    pid = find();
    if (pid <= 0) { LOG("game not running\n"); return 1; }
    LOG("game start %llu\n", (unsigned long long)game_start);
    if (!strcmp(cmd, "tprobe")) { int r0 = do_tprobe(); LOG("done (%d)\n", r0); return r0; } /* read-only: no NC needed */
    if (!strcmp(cmd, "pool")) { int r0 = do_pool(); LOG("done (%d)\n", r0); return r0; }
    if (!strcmp(cmd, "snap")) { int r0 = do_snap(); LOG("done (%d)\n", r0); return r0; } /* read-only */
    if (!strcmp(cmd, "zachs")) { int r0 = do_zachs(); LOG("done (%d)\n", r0); return r0; } /* read-only */
    if (!strcmp(cmd, "look")) { int r0 = do_look(); LOG("done (%d)\n", r0); return r0; } /* read-only */
    if (!strcmp(cmd, "comps")) { int r0 = do_comps(); LOG("done (%d)\n", r0); return r0; } /* read-only */
    if (!strcmp(cmd, "keys")) { int r0 = do_keys(); LOG("done (%d)\n", r0); return r0; } /* read-only */ /* read-only: no NC needed */
    if (!strcmp(cmd, "probe")) return do_probe();
    if (!strcmp(cmd, "key")) return do_key();
    LOG("Stand-ins unavailable. Use Change my look on the phone.\n");
    return 1;
}
#endif
