// core.c - the character logic of the PedSwitcher app: pedswap's game access (../pedswap/main.c, included for its
// functions) plus who-is-who, the switches and the look editor.
// A stand-in (Zach, or any named ped from peds.h) replaces one protagonist: he gets that protagonist's character link
// (phone, weapons, money: the switch binds them by it), and the protagonist is parked out of the world until the
// stand-in is left, when they come back where he stands and he is deleted.
// Looks (headswap.md): a ped's look is a 12-byte request (slot 07, layer 0) built from worn pieces (category, item,
// variant). A whole look is copied by applying the donor's request; a partial one by staging the player's look,
// swapping the pieces of some categories for the donor's, finalizing (our cave) and applying the result.
#define PEDCORE_LIB
#include <pthread.h>
#include <stdarg.h>
#include "main.c"
#include "core.h"
int core_fb_ok(void) { return ctl() != 0; }
#include "peds.h"
#include "cats.h"
#include "sid.h" /* the script-id cave (../pedswap/sid.asm) */
#include "guard.h" /* the autosave guard (../pedswap/guard.asm) */
#include "model.h" /* models by ID (../pedswap/model.asm): any ped, not only those with a character key */

#define K_JASON 0x072b3ff4u /* character-link keys read live */
#define K_LUCIA 0xd058819fu
#define M_JASON 0xFBF1DAE41545B75Dull /* model IDs */
#define M_LUCIA 0x6B13B6B43F959856ull
#define H_DELETE_PED 0x7033B20ull
#define DELREF 0xEBC7FA0ull /* 16 writable bytes in our data area for DELETE_PED's ref pointer */
#define STATEF "/data/pedswap/standin.bin"

/* entity natives for parking the protagonist (entity.md, statically verified handlers) */
#define H_SET_VISIBLE 0x6F60110ull   /* [P,visible] argc 3 */
#define H_SET_COLLISION 0x6F62A10ull /* [P,enabled,1,0] argc 5 */
#define H_FREEZE 0x6F641E0ull        /* [P,frozen] argc 3 */
#define H_SET_POSHEAD 0x6F753E0ull   /* [P,V(xy,z),heading rad,0,0,0.0f] argc 8 */

/* outfit natives (headswap.md) */
#define H_LOOK_READY 0x6FADD30ull  /* [K,T] -> bool */
#define H_LOOK_APPLY 0x6FACBF0ull  /* [P,K,T,0] -> bool */
#define H_STAGE_ALLOC 0x6FAEFA0ull /* [] -> h */
#define H_STAGE_CAPT 0x6FB2990ull  /* [P,h] -> bool */
#define H_STAGE_RM 0x6FB1940ull    /* [h,item] -> bool */
#define H_STAGE_ADD 0x6FAF1D0ull   /* [h,item|variant<<32] -> bool */
#define H_STAGE_FREE 0x6FAEEA0ull  /* [h] */
#define STAGE(h) (0xB506570ull + 0x80ull * ((h) & 0xffff))
#define NOSTAGE 0xffffffffu

/* head and face categories (Leonida's labels, headswap.md); everything else counts as body and clothes */
static const uint32_t HEAD_CATS[] = {0x378AD10C, 0x84533F51, 0x864B03AE, 0x83BC550A, 0x7C50AD43, 0xBC5D1108, 0x44D2709F,
                                     0x435C1AA9, 0xEA24B45E, 0x83A664E7, 0xBB5A1E47, 0x96EDAE5C};

static char g_msg[256];
static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vsnprintf(g_msg, sizeof g_msg, fmt, a);
    va_end(a);
    if (g) LOG("%s\n", g_msg);
}
const char *core_msg(void) { return g_msg; }

static uint64_t player_ent(void) { uint64_t p = 0; rd(0xE0DBCB0ull, &p, 8); return p; }
static uint64_t ent_arch(uint64_t e) { uint64_t a = 0; rd(e + 0x20, &a, 8); return a; }
static uint32_t ent_key(uint64_t e) { uint64_t X; uint32_t v; return ped_key(e, &X, &v); }
/* model_index with bulk reads (one read for a bucket's keys instead of one per key) */
static int model_index_fast(uint64_t id, uint32_t *out) {
    uint32_t cnt, n;
    uint64_t keys, vals;
    if (rd(REG + 4, &cnt, 4) || !cnt) return -1;
    uint64_t b = REG + 0x58 * (id % cnt);
    if (rd(b + 0xc, &n, 4) || rd(b + 0x10, &keys, 8) || rd(b + 0x20, &vals, 8) || !n || n > 4096) return -1;
    static uint64_t kb[4096];
    if (rd(keys, kb, 8ull * n)) return -1;
    for (uint32_t i = 0; i < n; i++) if (kb[i] == id) return rd(vals + 4ull * i, out, 4);
    return -1;
}
static uint64_t arch_of_model(uint64_t id) { uint32_t idx; return model_index_fast(id, &idx) ? 0 : archetype(idx); }
static int ch_of_key(uint32_t k) { return k == K_JASON ? CH_JASON : k == K_LUCIA ? CH_LUCIA : CH_NONE; }
static uint32_t key_of_ch(int c) { return c == CH_JASON ? K_JASON : K_LUCIA; }
static uint64_t protag_arch(int c) { return arch_of_model(c == CH_JASON ? M_JASON : M_LUCIA); }
const char *core_name(int c) { return c == CH_LUCIA ? "Lucia" : c == CH_JASON ? "Jason" : c == CH_ZACH ? "Zach" : "someone else"; }

/* ---- the ped list ---- */
int core_npeds(void) { return NPEDS; }
const char *core_ped_name(int i) { return i >= 0 && i < NPEDS ? PEDS[i].name : "?"; }
int core_ped_find(const char *name) { for (int i = 0; i < NPEDS; i++) if (!strcmp(PEDS[i].name, name)) return i; return 0; }
/* archetype -> ped index (only loaded models have an archetype: misses are retried at most every 10 s) */
static uint64_t g_parch[NPEDS];
static int ped_of_arch(uint64_t A) {
    static time_t last;
    if (!A) return -1;
    for (int i = 0; i < NPEDS; i++) if (g_parch[i] == A) return i;
    if (time(NULL) - last < 60) return -1; /* unknown archetypes (unlisted ambient peds) are common: rescan rarely */
    last = time(NULL);
    int hit = -1, known = 0;
    for (int i = 0; i < NPEDS; i++) { if (!g_parch[i] && (g_parch[i] = arch_of_model(PEDS[i].id)) == A && hit < 0) hit = i; known += g_parch[i] != 0; }
    LOG("ped names: %d of %d models loaded, rescan took %lds\n", known, NPEDS, (long)(time(NULL) - last));
    return hit;
}
/* a character-table key for a model ID (the model natives take a key; several keys can share a model) */
static int model_key(uint64_t id, uint32_t *key) {
    uint64_t t, grp; uint32_t ng;
    if (rd(0xB550480ull, &t, 8) || !t || rd(t, &ng, 4) || rd(t + 8, &grp, 8) || !ng || ng > 4096) return -1;
    static uint8_t blk[0x1310];
    for (uint32_t gi = 0; gi < ng; gi++) {
        if (rd(grp + 0x1310ull * gi, blk, sizeof blk)) return -1;
        for (int k = 0; k < 16; k++) {
            if (blk[k] & 0x80) continue;
            uint32_t kk; uint64_t v;
            memcpy(&kk, blk + 0x10 + 0x130 * k, 4); memcpy(&v, blk + 0x10 + 0x130 * k + 8, 8);
            if (v == id) { *key = kk; return 0; }
        }
    }
    return -1;
}

/* who the player is: a protagonist (their own model), a stand-in for one (other model, their link), or someone else */
int core_who(int *standin) {
    if (standin) *standin = CH_NONE;
    if (find_game() <= 0) return CH_NONE;
    uint64_t p = player_ent();
    if (!p) return CH_NONE;
    int c = ch_of_key(ent_key(p));
    if (c == CH_NONE) return CH_NONE;
    if (ent_arch(p) == protag_arch(c)) return c;
    if (standin) *standin = c;
    return CH_ZACH;
}
void core_player_name(char *b, int n) {
    int st, c = core_who(&st);
    if (c == CH_ZACH) {
        int i = ped_of_arch(ent_arch(player_ent()));
        snprintf(b, n, "%s (as %s)", i >= 0 ? PEDS[i].name : "a stand-in", core_name(st));
    } else snprintf(b, n, "%s", c == CH_NONE ? "-" : core_name(c));
}
/* the protagonist's own ped (their key and their model) */
static uint64_t find_protag(int c) {
    uint64_t p, hdr[6], A = protag_arch(c);
    if (!A || rd(0xEB99518ull, &p, 8) || !p || rd(p, hdr, sizeof hdr)) return 0;
    uint32_t stride = (uint32_t)hdr[1], cnt = (uint32_t)(hdr[1] >> 32), mask = (uint32_t)hdr[5];
    for (uint32_t i = 0; i < cnt && i < 0x2000; i++) {
        uint64_t e = hdr[0] + (uint64_t)i * stride; uint8_t t = 0; uint32_t fl = 0;
        rd(hdr[4] + 4ull * i, &fl, 4);
        if ((fl & mask) != mask || rd(e + 0x30, &t, 1) || t != 3) continue;
        if (ent_arch(e) == A && ent_key(e) == key_of_ch(c)) return e;
    }
    return 0;
}
static void ent_pos(uint64_t e, float xyz[3]) {
    int16_t c[2] = {0, 0};
    rd(e + 0x70, xyz, 12); rd(e + 0x7c, c, 4);
    xyz[0] += 32.0f * c[0]; xyz[1] += 32.0f * c[1];
}
/* a ped's 16-byte script ref, through the ref cave (validated: ped, model, round trip) */
static int ref_of(uint64_t e, uint64_t r[2]) {
    if (ensure_cave()) return -1;
    uint64_t a[2] = {e, ent_arch(e)}, n[3];
    if (nc("ref", G_MKREF, 2, a, n) || n[2] != 1) { LOG("no ref for %#llx (status %llu)\n", (unsigned long long)e, (unsigned long long)n[2]); return -1; }
    r[0] = n[0]; r[1] = n[1];
    return 0;
}
/* ---- vitals (vitals.md): health, max health, armour slots 0..5, sprint stamina carry across every switch ---- */
#define H_HP_GET 0x6F5D3F0ull     /* [P] -> int */
#define H_HP_SET 0x6F5E690ull     /* [P,hp,0,0,0,0] argc 7 */
#define H_HPMAX_GET 0x703C8E0ull  /* [P] -> int */
#define H_HPMAX_SET 0x70462E0ull  /* [P,max] argc 3 */
#define H_ARM_GET 0x7041E10ull    /* [P,slot] -> f32 (-1: no plate) */
#define H_ARM_CAP 0x704B4A0ull    /* [P,slot] -> f32 */
#define H_ARM_SET 0x7050880ull    /* [P,points_f,slot,0] argc 5 */
#define H_STA_GET 0x7038D70ull    /* [P] -> f32 */
#define H_STA_MAX 0x703DD00ull    /* [P] -> f32 */
#define H_STA_ADD 0x703D550ull    /* [P,delta_f] -> 0/1 */
struct vitals { int ok; int64_t hp, max; float arm[6], cap[6], sta, stamax; };
static int pcall(const char *nm, uint64_t h, const uint64_t P[2], int nx, uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3, uint64_t *ret) {
    uint64_t a[8] = {P[0], P[1], x0, x1, x2, x3, 0, 0}, o[3]; /* slots past x3 are zero */
    if (nc(nm, h, 2 + nx, a, o)) return -1;
    if (ret) *ret = o[0];
    return 0;
}
static void vitals_read(const uint64_t P[2], struct vitals *v) {
    uint64_t r;
    memset(v, 0, sizeof *v);
    if (pcall("health?", H_HP_GET, P, 0, 0, 0, 0, 0, &r)) return;
    v->hp = (int64_t)r;
    if (pcall("max health?", H_HPMAX_GET, P, 0, 0, 0, 0, 0, &r)) return;
    v->max = (int64_t)r;
    for (int s = 0; s < 6; s++) {
        v->arm[s] = v->cap[s] = -1;
        if (!pcall("armour?", H_ARM_GET, P, 1, s, 0, 0, 0, &r)) v->arm[s] = f32(r);
        if (!pcall("armour cap?", H_ARM_CAP, P, 1, s, 0, 0, 0, &r)) v->cap[s] = f32(r);
    }
    if (!pcall("stamina?", H_STA_GET, P, 0, 0, 0, 0, 0, &r)) v->sta = f32(r);
    if (!pcall("stamina max?", H_STA_MAX, P, 0, 0, 0, 0, 0, &r)) v->stamax = f32(r);
    v->ok = v->hp > 0 && v->max > 0;
}
static void vitals_apply(const uint64_t P[2], const struct vitals *src) {
    struct vitals d;
    if (!src->ok) { LOG("vitals: no valid snapshot - not carried\n"); return; }
    vitals_read(P, &d);
    LOG("vitals: from hp %lld/%lld sta %.0f/%.0f; target before hp %lld/%lld sta %.0f/%.0f\n", (long long)src->hp, (long long)src->max,
        src->sta, src->stamax, (long long)d.hp, (long long)d.max, d.sta, d.stamax);
    uint64_t r;
    if (d.max != src->max) pcall("set max health", H_HPMAX_SET, P, 1, (uint64_t)src->max, 0, 0, 0, NULL);
    if (!pcall("max health?", H_HPMAX_GET, P, 0, 0, 0, 0, 0, &r)) d.max = (int64_t)r;
    int64_t hp = src->hp < d.max ? src->hp : d.max;
    if (hp > 0 && hp != d.hp) pcall("set health", H_HP_SET, P, 5, (uint64_t)hp, 0, 0, 0, NULL); /* [P,hp,0,0,0,0] */
    for (int s = 0; s < 6; s++) {
        if (d.cap[s] < 0) continue; /* no plate in this slot on the target */
        float want = src->arm[s] > 0 ? src->arm[s] : 0;
        if (want > d.cap[s]) want = d.cap[s];
        if (want != d.arm[s]) pcall("set armour", H_ARM_SET, P, 3, bits(want), (uint64_t)s, 0, 0, NULL);
    }
    if (src->stamax > 0 && d.stamax > 0) {
        float fr = src->sta / src->stamax; fr = fr < 0 ? 0 : fr > 1 ? 1 : fr;
        float delta = d.stamax * fr - d.sta;
        if (delta > 0.5f || delta < -0.5f) pcall("add stamina", H_STA_ADD, P, 1, bits(delta), 0, 0, 0, NULL);
    }
    struct vitals a;
    vitals_read(P, &a);
    LOG("vitals: target after hp %lld/%lld sta %.0f/%.0f arm %.0f %.0f %.0f %.0f %.0f %.0f\n", (long long)a.hp, (long long)a.max, a.sta, a.stamax,
        a.arm[0], a.arm[1], a.arm[2], a.arm[3], a.arm[4], a.arm[5]);
}
static int switch_to(uint64_t e) {
    uint64_t r[2], o[3], sw[6] = {0}, P[2];
    struct vitals v;
    memset(&v, 0, sizeof v);
    if (ref_of(e, r)) return -1;
    if (!nc("PLAYER_PED_ID", H_PLAYERPED, 0, NULL, o)) { P[0] = o[0]; P[1] = o[1]; vitals_read(P, &v); }
    sw[1] = r[0]; sw[2] = r[1];
    if (nc("CHANGE_PLAYER_PED", H_CHANGE, 6, sw, o)) return -1;
    if (nc("PLAYER_PED_ID", H_PLAYERPED, 0, NULL, o) || o[0] != r[0] || o[1] != r[1]) { LOG("switch not confirmed\n"); return -1; }
    vitals_apply(r, &v); /* a partial carry is logged, never a switch failure */
    return 0;
}
/* parking a protagonist out of the world while a stand-in plays, and back */
static int ent_call(const char *nm, uint64_t h, uint64_t e, const uint64_t *x, int nx) {
    uint64_t r[2], a[8] = {0}, o[3];
    if (ref_of(e, r)) return -1;
    a[0] = r[0]; a[1] = r[1];
    for (int i = 0; i < nx && i < 6; i++) a[2 + i] = x[i];
    return nc(nm, h, 2 + nx, a, o);
}
static void park(uint64_t e) {
    uint64_t f1[1] = {1}, f0[1] = {0}, col[3] = {0, 1, 0};
    ent_call("FREEZE_ENTITY_POSITION 1", H_FREEZE, e, f1, 1);
    ent_call("SET_ENTITY_COLLISION 0", H_SET_COLLISION, e, col, 3);
    ent_call("SET_ENTITY_VISIBLE 0", H_SET_VISIBLE, e, f0, 1);
}
/* bring e back at xyz/hd; 0 when its pose reads back there */
static int unpark(uint64_t e, const float xyz[3], float hd) {
    uint64_t f0[1] = {0}, v1[1] = {1}, col[3] = {1, 1, 0};
    uint64_t ph[6] = {((uint64_t)bits(xyz[1]) << 32) | bits(xyz[0]), bits(xyz[2]), bits(hd), 0, 0, 0};
    ent_call("FREEZE_ENTITY_POSITION 0", H_FREEZE, e, f0, 1);
    ent_call("SET_ENTITY_POS_HEADING", H_SET_POSHEAD, e, ph, 6);
    ent_call("SET_ENTITY_COLLISION 1", H_SET_COLLISION, e, col, 3);
    ent_call("SET_ENTITY_VISIBLE 1", H_SET_VISIBLE, e, v1, 1);
    float p[3];
    for (int k = 0; k < 8; k++) {
        ent_pos(e, p);
        float dx = p[0] - xyz[0], dy = p[1] - xyz[1], dz = p[2] - xyz[2];
        if (dx * dx + dy * dy < 4.0f && dz > -3.0f && dz < 3.0f) return 0;
        msleep(250);
    }
    LOG("restore readback off: at %.1f %.1f %.1f, wanted %.1f %.1f %.1f\n", p[0], p[1], p[2], xyz[0], xyz[1], xyz[2]);
    return -1;
}
static float heading_of(uint64_t e) {
    uint64_t r[2], a[2], h[3];
    if (ref_of(e, r)) return 0;
    a[0] = r[0]; a[1] = r[1];
    return nc("heading", H_HEADING, 2, a, h) ? 0 : f32(h[0]);
}
/* give ped dst the character link of ped src (the old value is kept in link.bin, tagged with the game) */
static int link_to(uint64_t dst, uint64_t src) {
    uint64_t s = link_slot(src), d = link_slot(dst);
    uint16_t c = 0xffff, old = 0xffff;
    if (!s || !d || rd(s, &c, 2) || rd(d, &old, 2) || c == 0xffff) return -1;
    FILE *f = fopen("/data/pedswap/link.bin", "wb");
    if (!f) return -1;
    uint64_t b[3] = {d, old, (uint64_t)pid};
    fwrite(b, 8, 3, f); fclose(f);
    return wr(d, &c, 2);
}
#define H_CLAIM 0x6F6B500ull /* mission-entity claim [P,1,allowTakeover] argc 4 (entity.md) */
#define SPAWNF "/data/pedswap/spawned.bin" /* {pid, entity...}: the peds this app spawned in this game */
/* is entity e still a live ped in the pool slot it was in? */
static int ped_alive(uint64_t e, uint32_t H0) {
    uint64_t p, hdr[6]; uint32_t fl = 0, H = 0;
    if (rd(0xEB99518ull, &p, 8) || !p || rd(p, hdr, sizeof hdr)) return 0;
    uint32_t stride = (uint32_t)hdr[1], mask = (uint32_t)hdr[5];
    if (!stride || e < hdr[0]) return 0;
    uint64_t i = (e - hdr[0]) / stride;
    rd(hdr[4] + 4 * i, &fl, 4); rd(e + 0x9c, &H, 4);
    return (fl & mask) == mask && (!H0 || H == H0);
}
static void spawned_edit(uint64_t e, int add) {
    uint64_t b[65] = {0}; size_t n = 0;
    FILE *f = fopen(SPAWNF, "rb");
    if (f) { n = fread(b, 8, 65, f); fclose(f); }
    if (n < 1 || b[0] != (uint64_t)pid) { b[0] = pid; n = 1; }
    size_t m = 1;
    for (size_t i = 1; i < n; i++) if (b[i] != e) b[m++] = b[i];
    if (add && m < 65) b[m++] = e;
    f = fopen(SPAWNF, "wb");
    if (f) { fwrite(b, 8, m, f); fclose(f); }
}
/* the models this app spawned in this game, so Clean up also finds copies it lost track of (sparch.bin {pid, arch...}) */
#define SPARCHF "/data/pedswap/sparch.bin"
static size_t sparch_read(uint64_t b[17]) {
    size_t n = 0; FILE *f = fopen(SPARCHF, "rb");
    if (f) { n = fread(b, 8, 17, f); fclose(f); }
    return n >= 1 && b[0] == (uint64_t)pid ? n : 0;
}
static void sparch_add(uint64_t A) {
    uint64_t b[17] = {0}; size_t n = sparch_read(b);
    if (!A) return;
    if (!n) { b[0] = pid; n = 1; }
    for (size_t i = 1; i < n; i++) if (b[i] == A) return;
    if (n < 17) b[n++] = A; else { memmove(b + 1, b + 2, 8 * 15); b[16] = A; }
    FILE *f = fopen(SPARCHF, "wb");
    if (f) { fwrite(b, 8, n, f); fclose(f); }
}
static void park(uint64_t e);
/* delete a ped we spawned: claim it for this script, delete, verify; if it stays, hide it for good */
static int delete_ped(uint64_t e) {
    uint64_t r[2], a = DELREF, o[3], cl[4];
    uint32_t H = 0;
    rd(e + 0x9c, &H, 4);
    if (ref_of(e, r)) return -1;
    cl[0] = r[0]; cl[1] = r[1]; cl[2] = 1; cl[3] = 1;
    nc("claim", H_CLAIM, 4, cl, o);
    if (ref_of(e, r) || wr(DELREF, r, 16)) return -1;
    nc("DELETE_PED", H_DELETE_PED, 1, &a, o);
    for (int k = 0; k < 8; k++) { if (!ped_alive(e, H)) { spawned_edit(e, 0); return 0; } msleep(125); }
    LOG("ped %#llx survived DELETE_PED - hiding it instead\n", (unsigned long long)e);
    park(e);
    return -1;
}
/* remove every ped this app spawned in this game that is still around (not the player) */
static int cleanup(void) {
    uint64_t b[65] = {0}, pl = player_ent(); size_t n = 0;
    FILE *f = fopen(SPAWNF, "rb");
    if (f) { n = fread(b, 8, 65, f); fclose(f); }
    if (n < 1 || b[0] != (uint64_t)pid) { say("No leftover peds"); return 0; }
    int gone = 0, hid = 0;
    for (size_t i = 1; i < n; i++) {
        if (b[i] == pl) continue;
        if (!ped_alive(b[i], 0)) { spawned_edit(b[i], 0); continue; }
        if (delete_ped(b[i])) hid++; else gone++;
    }
    /* copies of the models we spawned that the list lost (an earlier run, a failed delete): within 150 m, not the
       player, not Jason or Lucia */
    uint64_t A[17], p, hdr[6]; size_t na = sparch_read(A);
    uint64_t pj = find_protag(CH_JASON), pL = find_protag(CH_LUCIA);
    float pp[3]; ent_pos(pl, pp);
    if (na > 1 && !rd(0xEB99518ull, &p, 8) && p && !rd(p, hdr, sizeof hdr)) {
        uint32_t stride = (uint32_t)hdr[1], cnt = (uint32_t)(hdr[1] >> 32), mask = (uint32_t)hdr[5];
        for (uint32_t i = 0; i < cnt && i < 0x2000; i++) {
            uint64_t e = hdr[0] + (uint64_t)i * stride; uint8_t t = 0; uint32_t fl = 0;
            rd(hdr[4] + 4ull * i, &fl, 4);
            if ((fl & mask) != mask || rd(e + 0x30, &t, 1) || t != 3 || e == pl || e == pj || e == pL) continue;
            uint64_t a = ent_arch(e); size_t k;
            for (k = 1; k < na && A[k] != a; k++) {}
            if (k == na) continue;
            float q[3]; ent_pos(e, q);
            float dx = q[0] - pp[0], dy = q[1] - pp[1], dz = q[2] - pp[2];
            if (dx * dx + dy * dy + dz * dz > 150.0f * 150.0f) continue;
            int pi = ped_of_arch(a);
            LOG("cleanup: stray %s %#llx at %.1f %.1f %.1f\n", pi >= 0 ? PEDS[pi].name : "ped", (unsigned long long)e, q[0], q[1], q[2]);
            if (delete_ped(e)) hid++; else gone++;
        }
    }
    say(hid ? "Removed %d leftover peds, hid %d the game wouldn't delete" : "Removed %d leftover peds", gone, hid);
    return 0;
}
/* models by their ID (the model cave: no character key needed; only phoned's code space), else by character key */
static uint64_t g_model_cave;
static int ensure_model(void) {
    g_model_cave = cave_place("ps.model", model_bin_len, 0);
    return cave_put("model", g_model_cave, model_bin, model_bin_len, NULL, 0);
}
struct mdl { uint64_t id; uint32_t key; int cave; };
static int model_req(const struct mdl *M, int op, uint64_t r[3]) {   /* op: 0 request, 1 loaded?, 2 no longer needed */
    static const char *nm[3] = {"REQUEST_MODEL", "model resident?", "SET_MODEL_AS_NO_LONGER_NEEDED"};
    if (M->cave) { uint64_t a[2] = {M->id, (uint64_t)op}; return nc(nm[op], g_model_cave, 2, a, r); }
    uint64_t m = M->key; static const uint64_t H[3] = {H_REQUEST, H_RESIDENT, H_RELEASE};
    return nc(nm[op], H[op], 1, &m, r);
}
/* spawn ped model i 2 m in front of ped e and return its entity */
static uint64_t spawn_model(int i, uint64_t e) {
    uint32_t idx;
    struct mdl M = {PEDS[i].id, 0, 0};
    if (model_index(PEDS[i].id, &idx)) { LOG("%s: no streaming index\n", PEDS[i].name); return 0; }
    M.cave = !ensure_model();
    if (!M.cave && model_key(PEDS[i].id, &M.key)) { LOG("%s: no character key (and no model cave)\n", PEDS[i].name); return 0; }
    uint64_t r[3];
    model_req(&M, 0, r);
    int ok = 0;
    for (int k = 0; k < 30 && !ok; k++) { if (model_req(&M, 1, r)) break; ok = (r[0] & 0xff) != 0; if (!ok) msleep(500); }
    if (!ok) { LOG("%s: model did not load\n", PEDS[i].name); return 0; }
    uint64_t A = archetype(idx);
    if (!A) { LOG("%s: no archetype\n", PEDS[i].name); return 0; }
    float p[3];
    ent_pos(e, p);
    float hd = heading_of(e), X = p[0] - 2.0f * sinf(hd), Y = p[1] + 2.0f * cosf(hd);
    if (ensure_cave()) return 0;
    uint64_t s[4] = {idx, bits(X), bits(Y), bits(p[2])}, n[3];
    if (nc("spawn", g_cave, 4, s, n)) return 0;
    uint32_t T = (uint32_t)n[2];
    if (T == 0 || T == 0xFFFFFFFFu) { LOG("spawn refused\n"); return 0; }
    uint64_t z = 0;
    float d = 0;
    for (int k = 0; k < 40; k++) { z = find_ped(A, X, Y, p[2], &d); if (z && d <= 25.0f) break; z = 0; msleep(250); }
    model_req(&M, 2, r);
    g_parch[i] = A;
    if (z) { spawned_edit(z, 1); sparch_add(ent_arch(z)); }
    return z;
}

/* ---- looks ---- */
static void looks_load(void);
static int g_guard_on = 1, g_guard_armed; static uint32_t g_guard_held;
static uint32_t g_phone_sid; static int g_probe_done, g_closed_seen, g_closed_reads; static char g_probe[160] = "Not checked yet: open the phone once";
static void looks_save(void);
static uint64_t g_orig_ent; /* the player ped whose own look is kept staged in g_orig_h (before its first edit) */
static uint32_t g_orig_h = NOSTAGE;
static int slot07(uint64_t e, uint64_t *C) {
    uint32_t H = 0, st = 0; uint64_t arr = 0, comp = 0, base = 0, mul = 0;
    if (rd(e + 0x9c, &H, 4) || (H & 0x3e0000) != 0x60000) return -1;
    rd(0xE0ECE4Cull, &st, 4); rd(0xE0ECE58ull, &arr, 8); rd(0xE0ECE68ull, &comp, 8);
    uint16_t c = 0xffff; rd(arr + 2ull * ((H & 0x1ffff) * st + 7), &c, 2);
    if (c == 0xffff) return -1;
    rd(comp + 0x70, &base, 8); rd(comp + 0x78, &mul, 8);
    *C = c * mul + base;
    return 0;
}
static int look_req(uint64_t e, uint64_t *K, uint32_t *T) {
    uint64_t C, lp = 0, L = 0; uint32_t nl = 0;
    *K = 0; *T = 0;
    if (slot07(e, &C)) return -1;
    rd(C + 0x154, &nl, 4); rd(C + 0x158, &lp, 8);
    if (nl < 1 || !lp || rd(lp, &L, 8) || !L) return -1;
    rd(L + 0x3e0, K, 8); rd(L + 0x3e8, T, 4);
    return *K ? 0 : -1;
}
/* worn pieces: category and item|variant<<32 */
static int pieces(uint64_t e, uint32_t *cat, uint64_t *pair, int max) {
    uint64_t C; uint32_t np = 0; int n = 0;
    if (slot07(e, &C)) return -1;
    rd(C + 0x160, &np, 4);
    for (uint32_t i = 0; i < np && n < max; i++) {
        uint64_t pg = 0, r0 = 0, r1 = 0, pr = 0; uint32_t c = 0;
        rd(C + 0x168 + 8ull * (i / 3), &pg, 8);
        if (!pg) continue;
        uint64_t row = pg + 0x28ull * (i % 3);
        rd(row, &r0, 8); rd(row + 8, &r1, 8);
        if (!r0 || !r1 || rd(r0 + 0x54, &c, 4) || rd(r1, &pr, 8)) continue;
        cat[n] = c; pair[n] = pr; n++;
    }
    return n;
}
static int is_head(uint32_t c) {
    for (size_t i = 0; i < sizeof HEAD_CATS / sizeof *HEAD_CATS; i++) if (HEAD_CATS[i] == c) return 1;
    return 0;
}
/* which part a category belongs to: head (hair, face), clothes (head accessories, tops, bottoms, feet, accessories),
 * body (base body, tattoos, body hair, effects). A category without a wardrobe section that only one of the two peds
 * has is an accessory of theirs (glasses, a bag): clothes. One both have is part of the base body. */
static int part_of(uint32_t c, int in_both) {
    if (is_head(c)) return PART_HEAD;
    for (int i = 0; i < NCATS; i++)
        if (CATS[i].cat == c) return CATS[i].sec <= 1 ? PART_HEAD : CATS[i].sec <= 6 ? PART_CLOTHES : PART_BODY;
    return in_both ? PART_BODY : PART_CLOTHES;
}
static int has_cat(const uint32_t *cs, int n, uint32_t c) { for (int i = 0; i < n; i++) if (cs[i] == c) return 1; return 0; }
static const char *part_name(int part) {
    return part == PART_HEAD ? "head" : part == PART_BODY ? "body" : part == PART_CLOTHES ? "clothes" : part == PART_NONHEAD ? "body and clothes" :
           part == PART_WALK ? "walk" : part == PART_HEIGHT ? "height" : "whole look";
}
static int part_match(int part, uint32_t c, int in_both) { int p = part_of(c, in_both); return part == PART_NONHEAD ? p != PART_HEAD : p == part; }
static int player_ref(uint64_t P[2]) {
    uint64_t o[3];
    if (nc("PLAYER_PED_ID", H_PLAYERPED, 0, NULL, o) || (!o[0] && !o[1])) return -1;
    P[0] = o[0]; P[1] = o[1];
    return 0;
}
static int stage_valid(uint32_t h) {
    uint32_t gen = 0;
    if ((h & 0xffff) == 0xffff || rd(STAGE(h) + 0x78, &gen, 4)) return 0;
    return (gen & 0xffff) == (h >> 16);
}
static void stage_free(uint32_t h) { uint64_t a = h, o[3]; if ((h & 0xffff) != 0xffff) nc("stage release", H_STAGE_FREE, 1, &a, o); }
/* a staging slot holding the player's current look */
static uint32_t stage_player(const uint64_t P[2]) {
    uint64_t o[3], a[3];
    if (nc("stage alloc", H_STAGE_ALLOC, 0, NULL, o)) return NOSTAGE;
    uint32_t h = (uint32_t)o[0];
    if ((h & 0xffff) == 0xffff) return NOSTAGE;
    a[0] = P[0]; a[1] = P[1]; a[2] = h;
    if (nc("stage capture", H_STAGE_CAPT, 3, a, o) || !(o[0] & 0xff)) { LOG("capture failed\n"); stage_free(h); return NOSTAGE; }
    return h;
}
/* finalize staging slot h, wait for its look to load, apply it to P */
static uint64_t g_last_K; /* the request stage_apply last applied */
static int stage_apply(uint32_t h, const uint64_t P[2]) {
    uint64_t a[5], o[3];
    if (ensure_final()) return -1;
    uint64_t K = 0; uint32_t T = 0;
    a[0] = h;
    int fin = nc("finalize", g_final_cave, 1, a, o) ? -1 : (int)(o[0] & 0xff);
    if (fin < 0) return -1;
    rd(STAGE(h), &K, 8); rd(STAGE(h) + 8, &T, 4);
    if (!fin) {   /* a slot finalizes once: applying it again (Reset twice, the hold) reuses the request it built */
        if (!K) { LOG("finalize failed\n"); return -1; }
        LOG("staged look already built (%#llx) - reapplying it\n", (unsigned long long)K);
    }
    uint64_t q[2] = {K, T};
    int ok = 0;
    for (int k = 0; k < 60 && !ok; k++) { if (nc("look ready?", H_LOOK_READY, 2, q, o)) return -1; ok = o[0] & 0xff; if (!ok) msleep(250); }
    if (!ok) { LOG("staged look %#llx never loaded\n", (unsigned long long)K); return -1; }
    a[0] = P[0]; a[1] = P[1]; a[2] = K; a[3] = T; a[4] = 0;
    if (nc("apply look", H_LOOK_APPLY, 5, a, o) || !(o[0] & 0xff)) return -1;
    g_last_K = K;
    return 0;
}
/* the edited look the app holds on the player: the game re-applies a character's own look on some events (respawn,
 * cutscenes...), so while the app runs it puts the edit back when the worn request drifts from it */
static uint64_t g_keep_ent, g_keep_K;
static uint32_t g_keep_h = NOSTAGE;
static void keep_drop(void) { if (stage_valid(g_keep_h)) stage_free(g_keep_h); g_keep_h = NOSTAGE; g_keep_ent = 0; }
static void keep_set(uint64_t pl, uint32_t h, uint64_t K) { if (g_keep_h != h) keep_drop(); g_keep_h = h; g_keep_ent = pl; g_keep_K = K; }
/* is the call block being served right now (the phone open)? a cheap check so the hold never waits 20 s */
static int nc_live(void) {
    uint32_t a = 0, b = 0;
    rd(AIDX, &a, 4);
    for (int k = 0; k < 6; k++) { msleep(50); rd(AIDX, &b, 4); if (b != a) return 1; }
    return 0;
}
/* calls with the phone closed go to the phone's script (it keeps running in the pause menu, where the scripts that
   serve unpinned calls stop): checked at most every 2 s, only once the phone's script id is known */
static uint32_t autopin(void) {
    static time_t last; static uint32_t pin; static int last_pid;
    time_t now = time(NULL);
    if (last_pid != pid) { last_pid = pid; last = 0; pin = 0; }
    if (!g_phone_sid) return 0;
    if (now - last >= 2) {
        uint32_t was = pin; last = now; pin = nc_live() ? 0 : g_phone_sid;
        if (pin != was) LOG("calls: %s\n", pin ? "the phone is closed - on the phone's script" : "the phone is open");
    }
    return pin;
}
static uint32_t walk_key(uint64_t e);
static uint64_t comp_of(uint64_t e, uint32_t slot);
static uint64_t g_walk_ent; static uint32_t g_walk_cur;
static int hold(void);
int core_hold(void) {
    if (find_game() <= 0) return 0;
    looks_load();
    int r = hold();
    if (r) looks_save();
    return r;
}
static int hold(void) {
    uint64_t pl = player_ent(), K, P[2]; uint32_t T;
    if (g_walk_cur && g_walk_ent == pl && walk_key(pl) && walk_key(pl) != g_walk_cur) { /* the game reselected its own walk */
        uint64_t C = comp_of(pl, 0x2C);
        if (C) { LOG("walk drifted to %#x - putting %#x back\n", walk_key(pl), g_walk_cur); wr(C + 0x2120, &g_walk_cur, 4); }
    }
    if (!g_keep_ent || g_keep_ent != pl || !stage_valid(g_keep_h) || look_req(pl, &K, &T) || K == g_keep_K) return 0;
    if (!nc_live() || player_ref(P)) return 0;
    static time_t win; static int n;
    if (time(NULL) - win > 60) { win = time(NULL); n = 0; }
    if (++n > 3) { LOG("look keeps drifting - no longer holding it\n"); keep_drop(); say("The game keeps changing your look - stopped holding it"); return 1; }
    LOG("look drifted (%#llx, held %#llx) - putting it back\n", (unsigned long long)K, (unsigned long long)g_keep_K);
    if (stage_apply(g_keep_h, P)) return -1;
    g_keep_K = g_last_K;
    say("The game changed your look - put it back");
    return 1;
}
/* keep the player's own look staged (once per player ped) so Reset can bring it back */
static void keep_orig(uint64_t pl, const uint64_t P[2]) {
    if (g_orig_ent == pl && stage_valid(g_orig_h)) return;
    if (stage_valid(g_orig_h)) stage_free(g_orig_h);
    g_orig_h = stage_player(P);
    g_orig_ent = g_orig_h != NOSTAGE ? pl : 0;
}

#define NEARMAX 16
static uint64_t g_near[NEARMAX];
static int g_nnear;
static pthread_mutex_t g_near_mu = PTHREAD_MUTEX_INITIALIZER;
/* named peds within 60 m of the player, nearest first; labels like "Jason · 3 m" */
int core_near(char lab[][48], int max) {
    uint64_t p, hdr[6], pl = player_ent();
    if (max > NEARMAX) max = NEARMAX;
    uint64_t ents[NEARMAX];
    float dist[NEARMAX];
    int n = 0;
    if (find_game() <= 0 || !pl || rd(0xEB99518ull, &p, 8) || !p || rd(p, hdr, sizeof hdr)) goto done;
    uint32_t stride = (uint32_t)hdr[1], cnt = (uint32_t)(hdr[1] >> 32), mask = (uint32_t)hdr[5];
    if (!stride || stride > 0x400 || !cnt || cnt > 0x20000) goto done;
    uint8_t *all = malloc((size_t)cnt * stride);
    uint32_t *fl = malloc((size_t)cnt * 4);
    float me[3];
    ent_pos(pl, me);
    if (all && fl && !rd(hdr[0], all, (size_t)cnt * stride) && !rd(hdr[4], fl, (size_t)cnt * 4))
        for (uint32_t i = 0; i < cnt; i++) {
            uint8_t *e = all + (size_t)i * stride;
            uint64_t ea = hdr[0] + (uint64_t)i * stride;
            if ((fl[i] & mask) != mask || e[0x30] != 3 || ea == pl) continue;
            float q[3]; int16_t c[2];
            memcpy(q, e + 0x70, 12); memcpy(c, e + 0x7c, 4);
            q[0] += 32.0f * c[0]; q[1] += 32.0f * c[1];
            float dx = q[0] - me[0], dy = q[1] - me[1], dz = q[2] - me[2], d = sqrtf(dx * dx + dy * dy + dz * dz);
            if (d > 60.0f || (n == max && d >= dist[n - 1])) continue;
            int k = n < max ? n++ : n - 1; /* insert sorted, dropping the farthest when full */
            for (; k > 0 && dist[k - 1] > d; k--) { dist[k] = dist[k - 1]; ents[k] = ents[k - 1]; }
            dist[k] = d; ents[k] = ea;
        }
    free(all); free(fl);
done:
    for (int k = 0; k < n; k++) {
        uint64_t A = ent_arch(ents[k]);
        int i = ped_of_arch(A);
        const char *nm = A == protag_arch(CH_JASON) ? "Jason" : A == protag_arch(CH_LUCIA) ? "Lucia" : i >= 0 ? PEDS[i].name : "Someone";
        snprintf(lab[k], 48, "%s \xc2\xb7 %d m", nm, (int)(dist[k] + 0.5f));
    }
    pthread_mutex_lock(&g_near_mu);
    memcpy(g_near, ents, sizeof(uint64_t) * n); g_nnear = n;
    pthread_mutex_unlock(&g_near_mu);
    return n;
}
static int look_from(uint64_t d, int part) {
    uint64_t pl = player_ent(), P[2];
    if (player_ref(P)) { say("Couldn't find the player"); return -1; }
    keep_orig(pl, P);
    if (part == PART_WHOLE) {
        uint64_t K, o[3], a[5]; uint32_t T;
        if (look_req(d, &K, &T)) { say("Can't read their look"); return -1; }
        uint64_t q[2] = {K, T};
        if (nc("look ready?", H_LOOK_READY, 2, q, o) || !(o[0] & 0xff)) { say("Their look isn't loaded"); return -1; }
        a[0] = P[0]; a[1] = P[1]; a[2] = K; a[3] = T; a[4] = 0;
        if (nc("apply look", H_LOOK_APPLY, 5, a, o) || !(o[0] & 0xff)) { say("The game refused the look"); return -1; }
        uint64_t K2; uint32_t T2;
        for (int k = 0; k < 20; k++) { if (!look_req(pl, &K2, &T2) && K2 == K) break; msleep(250); }
        uint32_t h = stage_player(P); /* the worn result, so it can be held and put back */
        if (h != NOSTAGE) keep_set(pl, h, K); else keep_drop();
        return 0;
    }
    static uint32_t pc[128], dc[128];
    static uint64_t pp[128], dp[128];
    int np = pieces(pl, pc, pp, 128), nd = pieces(d, dc, dp, 128);
    if (np < 0 || nd < 0) { say("Can't read the looks"); return -1; }
    uint32_t h = stage_player(P);
    if (h == NOSTAGE) { say("No free look slot"); return -1; }
    uint64_t a[2], o[3];
    int nrm = 0, nadd = 0;
    for (int i = 0; i < np; i++)
        if (part_match(part, pc[i], has_cat(dc, nd, pc[i]))) { a[0] = h; a[1] = (uint32_t)pp[i]; if (!nc("stage remove", H_STAGE_RM, 2, a, o)) nrm++; }
    for (int i = 0; i < nd; i++)
        if (part_match(part, dc[i], has_cat(pc, np, dc[i]))) { a[0] = h; a[1] = dp[i]; if (!nc("stage add", H_STAGE_ADD, 2, a, o) && (o[0] & 0xff)) nadd++; }
    LOG("look edit (%s): removed %d, added %d\n", part_name(part), nrm, nadd);
    int r = stage_apply(h, P);
    if (r) { stage_free(h); say("Couldn't build the new look"); return r; }
    keep_set(pl, h, g_last_K);
    return 0;
}
/* ---- walk and height (walk-height.md) ---- */
#define H_HEIGHT_PRESET 0x6FAD9A0ull /* [P,code] argc 3 -> bool */
#define H_GET_HEIGHT 0x7036EA0ull    /* [P] -> f32 */
static uint64_t comp_of(uint64_t e, uint32_t slot) {
    uint32_t H = 0, st = 0; uint64_t arr = 0, pools = 0, base = 0, mul = 0;
    if (rd(e + 0x9c, &H, 4) || (H & 0x3e0000) != 0x60000) return 0;
    rd(0xE0ECE4Cull, &st, 4); rd(0xE0ECE58ull, &arr, 8); rd(0xE0ECE68ull, &pools, 8);
    uint16_t c = 0xffff; rd(arr + 2ull * ((H & 0x1ffff) * st + slot), &c, 2);
    if (c == 0xffff) return 0;
    rd(pools + 16ull * slot, &base, 8); rd(pools + 16ull * slot + 8, &mul, 8);
    return base + c * mul;
}
static uint32_t walk_key(uint64_t e) { /* resolved base locomotion profile key */
    uint64_t C = comp_of(e, 0x2C), A = 0; uint32_t k = 0;
    if (!C || rd(C + 0x2128, &A, 8) || !A || rd(A + 8, &k, 4)) return 0;
    return k;
}
static uint32_t g_walk_orig; /* the player's own profile, for Reset (g_walk_ent / g_walk_cur: the held one) */
static int walk_from(uint64_t d) {
    uint64_t pl = player_ent(), C = comp_of(pl, 0x2C), L = 0;
    uint32_t k = walk_key(d), mine = walk_key(pl);
    if (!C || !k || !mine || rd(C + 0x1FD0, &L, 8) || L != pl) { say("Can't read the walk styles"); return -1; }
    if (g_walk_ent != pl) { g_walk_ent = pl; g_walk_orig = mine; }
    if (k == mine) { say("Already walking like that"); return 0; }
    wr(C + 0x2120, &k, 4); /* the requested profile: the game's locomotion update resolves and installs it */
    for (int i = 0; i < 20; i++) { msleep(100); if (walk_key(pl) == k) { LOG("walk profile %#x -> %#x\n", mine, k); g_walk_cur = k; return 0; } }
    LOG("walk profile %#x not taken (still %#x)\n", k, walk_key(pl));
    say("The game didn't take that walk style");
    return -1;
}
static void walk_reset(void) {
    uint64_t pl = player_ent(), C = comp_of(pl, 0x2C);
    g_walk_cur = 0;
    if (!C) return;
    if (g_walk_ent != pl || !g_walk_orig) {   /* no saved walk (changed before this app kept one): let the game pick its default */
        uint8_t one = 1; LOG("walk: no saved profile (%#x now) - asking the game for its default\n", walk_key(pl));
        wr(C + 0x6239, &one, 1);   /* the pending default-reselection flag (walk-height.md) */
        return;
    }
    if (walk_key(pl) != g_walk_orig) wr(C + 0x2120, &g_walk_orig, 4);
}
/* the height preset table of ped e's model: rows of {.., f32 factor @+8, u8 code @+0xC} */
static int preset_rows(uint64_t e, uint64_t *rows, uint32_t *cnt) {
    uint32_t on = 0; uint64_t tbl = 0, arch = ent_arch(e); uint16_t f = 0;
    if (rd(0xE95FC8Cull, &on, 4) || !on || rd(0xE95FC90ull, &tbl, 8) || !tbl || rd(arch + 0x294, &f, 2)) return -1;
    uint64_t grp = tbl + 0x28ull * ((f >> 2) & 1);
    if (rd(grp + 0x1C, cnt, 4) || rd(grp + 0x20, rows, 8) || !*rows || !*cnt || *cnt > 4096) return -1;
    return 0;
}
static int preset_code(uint64_t e, float want, int *code, float *got) {
    uint64_t rows; uint32_t n;
    if (preset_rows(e, &rows, &n)) return -1;
    float best = 1e9f;
    for (uint32_t i = 0; i < n; i++) {
        float fct; uint8_t c;
        if (rd(rows + 16ull * i + 8, &fct, 4) || rd(rows + 16ull * i + 0xC, &c, 1) || fct <= 0) continue;
        float dd = fct > want ? fct - want : want - fct;
        if (dd < best) { best = dd; *code = c; *got = fct; }
    }
    return best < 1e9f ? 0 : -1;
}
static float base_scale(uint64_t e) { uint64_t B = comp_of(e, 0x22); float f = 0; if (B) rd(B + 0x30, &f, 4); return f; }
static uint64_t g_height_ent; static float g_height_orig;
static int set_scale(uint64_t pl, float want) {
    uint64_t P[2], o[3]; int code; float got;
    if (player_ref(P) || preset_code(pl, want, &code, &got)) { say("No height presets for this character"); return -1; }
    uint64_t a[3] = {P[0], P[1], (uint64_t)code};
    if (nc("height preset", H_HEIGHT_PRESET, 3, a, o) || !(o[0] & 0xff)) { say("The game refused that height"); return -1; }
    LOG("height: wanted scale %.3f, preset %d = %.3f, now %.3f\n", want, code, got, base_scale(pl));
    return 0;
}
static int height_from(uint64_t d) {
    uint64_t pl = player_ent();
    float want = base_scale(d), mine = base_scale(pl);
    if (want <= 0 || mine <= 0) { say("Can't read their height"); return -1; }
    if (g_height_ent != pl) { g_height_ent = pl; g_height_orig = mine; }
    return set_scale(pl, want);
}
static void height_reset(void) {
    uint64_t pl = player_ent();
    float want = g_height_ent == pl ? g_height_orig : 0;
    if (want <= 0 && ent_arch(pl) == protag_arch(CH_JASON)) want = 1.027f;   /* Jason's own (measured); others: only a kept one */
    if (want > 0 && base_scale(pl) != want) set_scale(pl, want);
}
static int part_from(uint64_t d, int part) {
    if (part == PART_WALK) return walk_from(d);
    if (part == PART_HEIGHT) return height_from(d);
    return look_from(d, part);
}
static int look_copy(int src, int part) {
    pthread_mutex_lock(&g_near_mu);
    uint64_t d = src >= 0 && src < g_nnear ? g_near[src] : 0;
    pthread_mutex_unlock(&g_near_mu);
    if (!d) { say("Pick someone nearby first"); return -1; }
    int r = part_from(d, part);
    if (!r) say("Copied their %s", part_name(part));
    return r;
}
/* stay yourself (identity, voice, missions) but wear ped i's look: a hidden donor is spawned, copied from, deleted */
static int dress_as(int i, int part) {
    if (i < 0 || i >= NPEDS) return -1;
    uint64_t pl = player_ent();
    if (!pl) return -1;
    say("Fetching %s's look...", PEDS[i].name);
    uint64_t d = spawn_model(i, pl);
    if (!d) { say("%s didn't spawn", PEDS[i].name); return -1; }
    park(d);
    uint64_t K = 0; uint32_t T = 0, ok = 0;
    for (int k = 0; k < 40 && !ok; k++) { /* the donor's look builds a moment after the spawn */
        if (!look_req(d, &K, &T)) { uint64_t q[2] = {K, T}, o[3]; if (!nc("look ready?", H_LOOK_READY, 2, q, o)) ok = o[0] & 0xff; }
        if (!ok) msleep(250);
    }
    int r = ok || part == PART_WALK || part == PART_HEIGHT ? part_from(d, part) : -1;
    if (!ok) say("%s's look didn't load", PEDS[i].name);
    delete_ped(d);
    if (!r) say("Wearing %s's %s", PEDS[i].name, part_name(part));
    return r;
}
static void walk_reset(void);
static void height_reset(void);
/* what Reset needs, kept on disk for this game (a rebuilt or restarted app still undoes an earlier run's edits; the
 * staging slots stay allocated in the game, checked by their generation before use) */
#define LOOKF "/data/pedswap/looks.bin"
struct looks_rec { int32_t pid; uint32_t orig_h, keep_h, walk_orig, walk_cur; float height_orig;
                   uint64_t orig_ent, keep_ent, keep_K, walk_ent, height_ent; };
static int g_looks_pid;
static void looks_load(void) {
    if (g_looks_pid == pid) return;
    if (g_looks_pid) LOG("a new game (pid %d, was %d): forgetting the last game's looks, walk, height and peds\n", (int)pid, g_looks_pid);
    g_looks_pid = pid;
    /* everything held is the last game's: its entities, staging slots and archetypes mean nothing in this one (an
     * earlier build kept them and re-wrote the old walk into each new game) */
    g_orig_ent = g_keep_ent = g_keep_K = g_walk_ent = g_height_ent = 0;
    g_orig_h = g_keep_h = NOSTAGE; g_walk_orig = g_walk_cur = 0; g_height_orig = 0;
    memset(g_parch, 0, sizeof g_parch); g_nnear = 0;
    g_guard_armed = 0;
    g_phone_sid = 0; g_probe_done = g_closed_seen = g_closed_reads = 0; snprintf(g_probe, sizeof g_probe, "Not checked yet: open the phone once");
    struct looks_rec r; FILE *f = fopen(LOOKF, "rb");
    if (!f) return;
    int ok = fread(&r, sizeof r, 1, f) == 1; fclose(f);
    if (!ok || r.pid != pid) return;
    g_orig_h = r.orig_h; g_orig_ent = r.orig_ent; g_keep_h = r.keep_h; g_keep_ent = r.keep_ent; g_keep_K = r.keep_K;
    g_walk_orig = r.walk_orig; g_walk_cur = r.walk_cur; g_walk_ent = r.walk_ent; g_height_orig = r.height_orig; g_height_ent = r.height_ent;
    LOG("kept looks of this game loaded (own look %s, held look %s)\n", stage_valid(g_orig_h) ? "kept" : "none", stage_valid(g_keep_h) ? "held" : "none");
}
static void looks_save(void) {
    struct looks_rec r = {pid, g_orig_h, g_keep_h, g_walk_orig, g_walk_cur, g_height_orig, g_orig_ent, g_keep_ent, g_keep_K, g_walk_ent, g_height_ent};
    FILE *f = fopen(LOOKF, "wb");
    if (f) { fwrite(&r, sizeof r, 1, f); fclose(f); }
}
/* ---- the game build check: PedSwitcher 0.1 knows one build, PPSA38500 01.002.001. Its version file must say so and
   five game functions it calls must start with that build's bytes; otherwise nothing is written or called. ---- */
#define GAME_TITLE "PPSA38500"
#define GAME_VER "01.002.001"
static const struct { uint64_t va; uint8_t b[24]; } GAME_SIG[] = {
    {0x2ef2290ull, {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x54,0x53,0x48,0x81,0xec,0x30,0x02,0x00,0x00,0x4c,0x8b,0x25,0xff,0x7c,0x8f}},
    {0xc794e0ull, {0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0xc5,0xfa,0x10,0x05,0xed,0x0d,0x40,0x09,0xc7,0x47,0x0c,0xff,0xff,0x3f,0x00,0x45,0x31}},
    {0xc962f0ull, {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x28,0x48,0x8b,0x05,0xa0,0x3c,0xb5,0x09}},
    {0x6048470ull, {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x53,0x48,0x83,0xec,0x68,0x4c,0x8b,0x3d,0x24,0x1b,0x7a,0x04,0x89,0xfb,0x48,0x8d}},
    {0x6faefa0ull, {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x54,0x53,0x48,0x83,0xec,0x10,0x4c,0x8b,0x25,0xf2,0xaf,0x83,0x03,0x48,0x89}},
};
static int g_game_pid = -1, g_game_ok;
static char g_game_why[96];
static int json_str(const char *js, const char *key, char *out, size_t n) {
    char k[48]; snprintf(k, sizeof k, "\"%s\"", key);
    const char *p = strstr(js, k); if (!p) return -1;
    p = strchr(p + strlen(k), ':'); if (!p) return -1;
    p = strchr(p, '"'); if (!p) return -1;
    const char *e = strchr(++p, '"'); if (!e || (size_t)(e - p) >= n) return -1;
    memcpy(out, p, e - p); out[e - p] = 0; return 0;
}
static int game_supported(void) {
    if (g_game_pid == pid) return g_game_ok;
    g_game_pid = pid; g_game_ok = 0;
    static const char *PJ[] = {"/mnt/sandbox/pfsmnt/" GAME_TITLE "-app0-patch0-union/sce_sys/param.json",
                               "/mnt/sandbox/pfsmnt/" GAME_TITLE "-app0/sce_sys/param.json",
                               "/mnt/sandbox/pfsmnt/" GAME_TITLE "-app0/sce_sys/target-param.json"};
    char js[8192], ver[32] = "", title[32] = "";
    for (unsigned i = 0; i < sizeof PJ / sizeof *PJ && !ver[0]; i++) {
        FILE *f = fopen(PJ[i], "rb"); if (!f) continue;
        size_t n = fread(js, 1, sizeof js - 1, f); fclose(f); js[n] = 0;
        if (json_str(js, "contentVersion", ver, sizeof ver) || json_str(js, "titleId", title, sizeof title)) ver[0] = 0;
    }
    if (!ver[0]) snprintf(g_game_why, sizeof g_game_why, "Couldn't read the game's version");
    else if (strcmp(title, GAME_TITLE) || strcmp(ver, GAME_VER)) snprintf(g_game_why, sizeof g_game_why, "Game %s %s isn't supported (needs %s %s)", title, ver, GAME_TITLE, GAME_VER);
    else {
        g_game_ok = 1;
        for (unsigned i = 0; i < sizeof GAME_SIG / sizeof *GAME_SIG; i++) {
            uint8_t b[24];
            if (rd(GAME_SIG[i].va, b, sizeof b) || memcmp(b, GAME_SIG[i].b, sizeof b)) {
                g_game_ok = 0; snprintf(g_game_why, sizeof g_game_why, "This game build doesn't match %s (code at %#llx differs)", GAME_VER, (unsigned long long)GAME_SIG[i].va); break; }
        }
    }
    LOG("game check: %s\n", g_game_ok ? GAME_TITLE " " GAME_VER " - supported" : g_game_why);
    return g_game_ok;
}
static uint64_t g_sid_cave, g_guard_cave;
static int g_guard_failed;   /* guard install failures in a row: report the first only */
static int ensure_sid(void) {   /* (the old rebuild cave at the fixed spot is ours to replace) */
    g_sid_cave = cave_place("ps.sid", sid_bin_len, SID_CAVE);
    return cave_put("script-id", g_sid_cave, sid_bin, sid_bin_len, rebuild_old_bin, sizeof rebuild_old_bin);
}

/* ---- the autosave guard's groundwork (step 1, read-only): which script can serve calls with the phone closed ----
 * With the phone open, a call through the phone's cave runs on the phone's script: the script-id cave names it.
 * With the phone closed, phoned 0.2.0's always-on hook serves NCREQ 4 on whichever script NCSID names, if that
 * script still calls PLAYER_PED_ID. The probe watches NCSEEN for the phone's script and then makes one harmless
 * call (PLAYER_PED_ID, a getter) pinned to it, phone closed: NCVIA 2 + NCWHO = that id means the path works. */
static int nc_has_always_on(void) {
    char b[128] = {0}; FILE *f = fopen("/data/fruitbasket/phoned/version", "r");
    if (!f) return 0;
    if (!fgets(b, sizeof b, f)) b[0] = 0;
    fclose(f);
    return strstr(b, " nc") != NULL || strstr(b, "nc\n") != NULL;
}
static void probe_say(const char *fmt, ...) {
    char b[160]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (strcmp(b, g_probe)) { snprintf(g_probe, sizeof g_probe, "%s", b); LOG("guard check: %s\n", b); }
}
void core_guard_status(char *b, int n) {
    snprintf(b, n, "%s %s", g_guard_armed ? "Holding saves while you're a stand-in." : "Idle: you're not a stand-in, so saving is untouched.", g_probe);
}
int core_guard_probe(void) {
    if (find_game() <= 0) return 0;
    if (!game_supported()) { if (!g_probe_done) { probe_say("%s", g_game_why); g_probe_done = 1; } return 0; }
    looks_load();
    if (g_probe_done) return 0;
    int phone_open = nc_live();   /* the phone's cave serves calls only while the phone is open */
    if (!nc_has_always_on()) { probe_say("This FruitBasket can't call the game with the phone closed (needs 0.2.0)"); return 0; }
    uint64_t o[3];
    if (!g_phone_sid) {
        if (!phone_open) return 0;
        if (ensure_sid() || nc("script id", g_sid_cave, 0, NULL, o) || !(uint32_t)o[0]) { probe_say("Couldn't read the phone's script id"); return 0; }
        g_phone_sid = (uint32_t)o[0];
        probe_say("Phone script is %u: close the phone to finish the check", g_phone_sid);
        return 1;
    }
    if (phone_open) return 0;
    /* phone closed: is the phone's script still running (still calling PLAYER_PED_ID)? */
    uint32_t seen[8] = {0}, b0 = 0, b1 = 0;
    rd(NCBEAT, &b0, 4); msleep(300); rd(NCBEAT, &b1, 4); rd(NCSEEN, seen, sizeof seen);
    if (b1 == b0) { probe_say("The always-on hook isn't running (no calls through it)"); return 0; }
    g_closed_reads++;
    if (seen[g_phone_sid & 7] == g_phone_sid) g_closed_seen++;
    if (g_closed_reads <= 10) LOG("guard check: phone closed, hook %u calls/0.3 s, seen %u %u %u %u %u %u %u %u\n", b1 - b0,
        seen[0], seen[1], seen[2], seen[3], seen[4], seen[5], seen[6], seen[7]);
    if (!g_closed_seen) {
        if (g_closed_reads >= 10) probe_say("Phone script %u stops when the phone closes: the guard will use another script", g_phone_sid);
        return 0;
    }
    /* one pinned call with the phone closed */
    g_nc_pin = g_phone_sid; g_nc_wait_ms = 3000;
    uint32_t via = 0, who = 0;
    int r = nc("PLAYER_PED_ID (pinned, phone closed)", H_PLAYERPED, 0, NULL, o);
    rd(NCVIA, &via, 4); rd(NCWHO, &who, 4);
    g_nc_pin = 0; g_nc_wait_ms = 20000;
    g_probe_done = 1;
    if (!r && via == 2 && who == g_phone_sid && (o[0] || o[1])) probe_say("Ready: calls work with the phone closed (on phone script %u)", g_phone_sid);
    else probe_say("Calls with the phone closed failed (script %u: %s, via %u, ran on %u)", g_phone_sid, r ? "no answer" : "answered", via, who);
    return 1;
}

static int look_reset(void) {
    uint64_t P[2], pl = player_ent();
    int c = ch_of_key(ent_key(pl)), real = (c == CH_JASON || c == CH_LUCIA) && ent_arch(pl) == protag_arch(c);
    walk_reset(); height_reset();
    keep_drop();
    if (g_orig_ent != pl || !stage_valid(g_orig_h)) { say(real ? "Your own look is back (it didn't change)" : "Walk and height reset (the look was never changed)"); return 0; }
    if (player_ref(P)) return -1;
    int r = stage_apply(g_orig_h, P);
    say(r ? "Couldn't restore the look" : "Your own look is back");
    return r;
}

/* ---- the autosave guard (autosave-guard.md) ----
 * Only while a stand-in is active and the setting is on: the four save operations' update methods (vtable +0x10)
 * point at the guard cave, which keeps a save queued ("pending") while GARM is set and our heartbeat is fresh.
 * When it holds one (GHELD climbs) the worker brings back the real Jason or Lucia (phone closed: calls pinned to the
 * phone's script), clears GARM so the save runs from its start, waits for the queue to empty, then becomes the
 * stand-in again. Not a stand-in, or the setting off: the vtables are the game's own and saving is untouched. */
#define GARM 0xEBC7FC0ull
#define GHELD 0xEBC7FC4ull
#define GSEEN 0xEBC7FC8ull
#define GTSC 0xEBC7FD0ull
#define GFIRST 0xEBC7FD8ull   /* when the cave began holding (it lets go ~5-10 s later, whatever the heartbeat) */
#define SAVEQ_COUNT 0xC45D768ull   /* operations in the save queue */
static const uint64_t SAVE_VT[4][2] = {{0xA5BDFE0ull, 0x698FA30ull}, {0xA5BDFA0ull, 0x698EEC0ull},   /* {vtable, update} */
                                       {0xA5BE0E0ull, 0x69907E0ull}, {0xA5BE120ull, 0x6990C90ull}};
void core_guard_enable(int on) { g_guard_on = on; g_guard_failed = 0; }
static uint32_t saveq_count(void) { uint32_t n = 0; rd(SAVEQ_COUNT, &n, 4); return n; }
/* is a save that the guard would hold in the queue? (vtable 0xA5BE0E0 on a context other than the game save
   0xC442D28 never is: the guard cave lets those through, and the game queues them after every player switch) */
static int saveq_blocking(void) {
    uint32_t n = saveq_count(), cur = 0;
    if (!n) return 0;
    rd(0xC45D764ull, &cur, 4);
    for (uint32_t k = 1; k <= n && k <= 24; k++) {
        uint64_t op = 0, vt = 0, ctx = 0; uint32_t sel = 99;
        if (rd(0xC45D6A0ull + 8ull * ((cur + k) % 24), &op, 8) || !op || rd(op, &vt, 8)) return 1;
        if (vt == 0xA5BE0E0ull && !rd(op + 0x14, &sel, 4) && sel < 4 && !rd(0xA2D2EE0ull + 8ull * sel, &ctx, 8) && ctx && ctx != 0xC442D28ull) continue;
        return 1;
    }
    return 0;
}
static const char *hms(void) {
    static char b[16]; time_t t = time(NULL); struct tm m; localtime_r(&t, &m);
    snprintf(b, sizeof b, "%02d:%02d:%02d", m.tm_hour, m.tm_min, m.tm_sec);
    return b;
}
/* passive: log every save that enters the queue (which operation, who is playing) and how long it stayed */
static void saveq_watch(void) {
    static uint32_t was; static time_t t0, last;
    time_t now = time(NULL);
    if (now == last) return;
    last = now;
    uint32_t n = saveq_count();
    if (n && !was) {
        uint32_t cur = 0, ph = 0; uint64_t op = 0, vt = 0; int st, c = core_who(&st);
        rd(0xC45D764ull, &cur, 4); rd(0xC45D6A0ull + 8ull * ((cur + 1) % 24), &op, 8);
        if (op) { rd(op, &vt, 8); rd(op + 0x10, &ph, 4); }
        LOG("%s save queued (%u): op %#llx vtable %#llx phase %u, playing %s%s\n", hms(), n, (unsigned long long)op,
            (unsigned long long)vt, ph, c == CH_ZACH ? "a stand-in for " : "", core_name(c == CH_ZACH ? st : c));
        t0 = now;
    } else if (!n && was) LOG("%s save queue empty after %lds\n", hms(), (long)(now - t0));
    was = n;
}
/* Autosave requests while a stand-in plays: the script autosave request (native 0x70C5EF0) turns a request away when
   the game's byte 0xC443071 is nonzero, the same stock path as autosave being off. Every player switch makes the game
   ask for an autosave within a few seconds, so holding those (and bouncing to Jason for each) only loops. Set while
   the guard is armed, put back as it was when it disarms; the old value is kept in asblock.bin in case this app dies. */
#define ASBLOCK 0xC443071ull
#define ASBLOCKF "/data/pedswap/asblock.bin"
static int g_asb_set; static uint8_t g_asb_old; static int g_asb_pid;
static int asblock_file(uint8_t *old) {
    uint64_t b[2]; size_t n = 0; FILE *f = fopen(ASBLOCKF, "rb");
    if (f) { n = fread(b, 8, 2, f); fclose(f); }
    if (n == 2 && b[0] == (uint64_t)pid) { *old = (uint8_t)b[1]; return 1; }
    return 0;
}
static void asblock_on(void) {
    uint8_t v = 0, one = 1;
    if (g_asb_pid != pid) { g_asb_set = 0; g_asb_pid = pid; }   /* a relaunched game starts with the byte as the game set it */
    if (rd(ASBLOCK, &v, 1)) return;
    if (!g_asb_set) {
        if (!asblock_file(&g_asb_old)) {
            g_asb_old = v;
            FILE *f = fopen(ASBLOCKF, "wb");
            if (f) { uint64_t b[2] = {(uint64_t)pid, v}; fwrite(b, 8, 2, f); fclose(f); }
        }
        g_asb_set = 1;
        LOG("autosave requests: turned away while the stand-in plays (byte was %u)\n", g_asb_old);
    }
    if (v != 1) wr(ASBLOCK, &one, 1);
}
static void asblock_off(void) {
    uint8_t v = 0, old;
    if (g_asb_pid != pid) { g_asb_set = 0; g_asb_pid = pid; }
    if (!g_asb_set && !asblock_file(&old)) return;
    if (g_asb_set) old = g_asb_old;
    if (!rd(ASBLOCK, &v, 1) && v == 1 && old != 1) wr(ASBLOCK, &old, 1);
    g_asb_set = 0; remove(ASBLOCKF);
    LOG("autosave requests: accepted again\n");
}
static void guard_beat(void) { uint64_t t = __builtin_ia32_rdtsc(); wr(GTSC, &t, 8); }
/* the save vtables' update pointers go through phoned (FruitBasket 0.2.0 fb_rodata_write: a compare-and-write in the
   game's read-only data, one tag per entry, kept by phoned for the game's run). This app writes no game memory there. */
static const char *const SAVE_TAG[4] = {"ps.save0", "ps.save1", "ps.save2", "ps.save3"};
/* the first build's guard block, if an entry still points at it (asked only then: it is the same block again) */
static uint64_t guard_old(void) {
    static uint64_t a; static int asked;
    uint64_t cur = 0;
    if (asked && asked != pid) { asked = 0; a = 0; }   /* a relaunched game */
    if (asked) return a;
    for (int i = 0; i < 4; i++)
        if (!rd(SAVE_VT[i][0] + 0x10, &cur, 8) && cur != SAVE_VT[i][1] && (!g_guard_cave || cur != g_guard_cave)) {
            asked = pid; a = cave_place("ps.guard", 160, 0);
            LOG("autosave guard: the first build's block is %#llx (vtable %d points at %#llx)\n", (unsigned long long)a, i, (unsigned long long)cur);
            return a;
        }
    return 0;
}
/* entry i from `from` to `to` (0 when it already holds `to`); a first-build pointer is accepted in place of `from` */
static int save_vt_set(int i, uint64_t from, uint64_t to) {
    uint64_t at = SAVE_VT[i][0] + 0x10, o = guard_old();
    int st = fb_rodata_write(SAVE_TAG[i], at, &to, &from, 8);
    if (st == PH_CODE_BUSY && o && o != from) st = fb_rodata_write(SAVE_TAG[i], at, &to, &o, 8);
    if (st != PH_CODE_OK) LOG("save vtable %#llx +0x10: phoned didn't write it (%s)\n", (unsigned long long)SAVE_VT[i][0], fb_code_err(st));
    return st == PH_CODE_OK ? 0 : -1;
}
static int guard_install(void) {
    /* "ps.guard2": the guard grew past the first build's 160-byte "ps.guard" block (only phoned's code space) */
    g_guard_cave = cave_place("ps.guard2", guard_bin_len, 0);
    if (cave_put("guard", g_guard_cave, guard_bin, guard_bin_len, NULL, 0)) return -1;
    for (int i = 0; i < 4; i++) if (save_vt_set(i, SAVE_VT[i][1], g_guard_cave)) return -1;
    return 0;
}
static void guard_uninstall(void) {
    for (int i = 0; i < 4; i++) if (g_guard_cave) save_vt_set(i, g_guard_cave, SAVE_VT[i][1]);
}
static void guard_disarm(void) {
    uint32_t z = 0; wr(GARM, &z, 4);
    if (g_guard_armed) { guard_uninstall(); LOG("autosave guard: off (saves are the game's own again)\n"); }
    g_guard_armed = 0;
    asblock_off();
}
/* arm before the stand-in is linked: refuse while a save is under way (it may already have read the protagonist) */

static int guard_arm(void) {
    if (!g_guard_on) return 0;
    for (int k = 0; k < 40 && saveq_blocking(); k++) msleep(250);   /* a save just starting: give it 10 s */
    if (saveq_blocking()) { say("The game is saving - try again in a few seconds"); return -1; }
    if (guard_install()) {
        guard_uninstall();
        if (!g_guard_failed++) say("Couldn't set up the autosave guard (turn it off in Settings to go ahead anyway)");
        return -1;
    }
    g_guard_failed = 0;
    guard_beat();
    uint64_t z0 = 0; wr(GFIRST, &z0, 8);
    uint32_t one = 1; wr(GARM, &one, 4); rd(GHELD, &g_guard_held, 4);
    g_guard_armed = 1;
    asblock_on();
    LOG("autosave guard: on (saves wait while you're a stand-in)\n");
    return 0;
}
/* the guard heartbeat, at most once a second. Game memory is only ever touched from the worker thread: the kernel
   read/write helpers are not thread-safe (a beat from the app's main thread during a Become hung the app) */
void core_guard_beat(void) {
    static time_t last;
    time_t now = time(NULL);
    if (g_game_ok) saveq_watch();
    if (!g_guard_armed || now == last) return;
    last = now; guard_beat(); asblock_on();
}

/* ---- the switches ---- */
static int to_protag(int c) {
    int st, cur = core_who(&st);
    if (cur == c) { say("Already %s", core_name(c)); return 0; }
    if (cur == CH_ZACH) {
        uint64_t z = player_ent(), back = find_protag(st);
        if (!back) { say("Can't find %s to bring back", core_name(st)); return -1; }
        float p[3];
        ent_pos(z, p);
        float hd = heading_of(z);
        if (unpark(back, p, hd)) { say("%s didn't come back to your spot - staying", core_name(st)); return -1; }
        uint64_t tgt = c == st ? back : find_protag(c);
        if (!tgt || switch_to(tgt)) { say("Switch to %s failed", core_name(c)); return -1; }
        int ul = do_unlink(), dl = delete_ped(z);
        remove(STATEF);
        guard_disarm();
        if (ul || dl) { say("You are %s (%s)", core_name(c), ul ? "stand-in's link not restored" : "stand-in not deleted"); return -1; }
        say("You are %s", core_name(c));
        return 0;
    }
    uint64_t tgt = find_protag(c);
    if (!tgt || switch_to(tgt)) { say("Switch to %s failed", core_name(c)); return -1; }
    say("You are %s", core_name(c));
    return 0;
}
static int to_model(int i, int standin) {
    if (i < 0 || i >= NPEDS) return -1;
    int st, cur = core_who(&st);
    if (cur == CH_ZACH && st == standin && ped_of_arch(ent_arch(player_ent())) == i) { say("Already %s", PEDS[i].name); return 0; }
    if (cur != standin && to_protag(standin)) return -1; /* be the protagonist the stand-in replaces first */
    uint64_t pe = find_protag(standin);
    if (!pe) { say("Can't find %s", core_name(standin)); return -1; }
    say("Spawning %s...", PEDS[i].name);
    uint64_t z = spawn_model(i, pe);
    if (!z) { say("%s didn't spawn", PEDS[i].name); return -1; }
    if (guard_arm()) { delete_ped(z); return -1; }
    if (link_to(z, pe)) { guard_disarm(); delete_ped(z); say("Couldn't give %s the phone and weapons", PEDS[i].name); return -1; }
    if (switch_to(z)) { guard_disarm(); do_unlink(); delete_ped(z); say("Switch to %s failed", PEDS[i].name); return -1; }
    park(pe);
    FILE *f = fopen(STATEF, "wb");
    if (f) { uint64_t b[2] = {(uint64_t)standin, (uint64_t)pid}; fwrite(b, 8, 2, f); fclose(f); }
    say("You are %s (as %s)", PEDS[i].name, core_name(standin));
    return 0;
}

/* a save is being held: be the real character for it, then the same stand-in again.
 * The stand-in is parked (hidden, frozen), not deleted, so coming back is a plain switch - no new spawn.
 * Saves often come in a chain: wait until the queue has stayed empty a few seconds before going back, and if the
 * game keeps asking anyway, stay as the real character rather than loop. */
static time_t g_last_return;   /* when the guard last made the stand-in play again */
static int save_out(int st, uint64_t z, uint64_t *back) {   /* the stand-in z steps aside, the protagonist plays */
    float p[3]; ent_pos(z, p);
    float hd = heading_of(z);
    uint64_t b = find_protag(st);
    if (!b) { LOG("autosave guard: can't find %s\n", core_name(st)); return -1; }
    if (unpark(b, p, hd) || switch_to(b)) return -1;
    do_unlink();
    park(z);
    remove(STATEF);
    *back = b;
    return 0;
}
static int save_in(int st, uint64_t z, uint32_t H, int pi, uint64_t back) {   /* the parked stand-in plays again */
    if (!ped_alive(z, H) || ped_of_arch(ent_arch(z)) != pi) { LOG("autosave guard: the parked stand-in is gone - spawning again\n"); return to_model(pi, st); }
    if (guard_arm()) return -1;
    float p[3]; ent_pos(back, p);
    float hd = heading_of(back);
    if (unpark(z, p, hd)) LOG("autosave guard: stand-in pose readback off (going ahead)\n");
    if (link_to(z, back)) { guard_disarm(); park(z); return -1; }
    if (switch_to(z)) { guard_disarm(); do_unlink(); park(z); return -1; }
    park(back);
    FILE *f = fopen(STATEF, "wb");
    if (f) { uint64_t b[2] = {(uint64_t)st, (uint64_t)pid}; fwrite(b, 8, 2, f); fclose(f); }
    return 0;
}
static int guard_service(void) {
    int st, cur = core_who(&st);
    if (!g_guard_armed) return 0;
    if (!g_guard_on || cur != CH_ZACH) { guard_disarm(); return 0; }   /* setting turned off, or not a stand-in any more */
    uint32_t held = 0, arm = 1; rd(GHELD, &held, 4); rd(GARM, &arm, 4);
    if (!arm) {   /* the cave let a save go by itself (held too long, or no heartbeat): it went through as the stand-in */
        LOG("autosave guard: the cave released a save by itself (held %u times)\n", held - g_guard_held);
        guard_disarm(); say("A save went through while you were a stand-in (it couldn't wait any longer)"); return 1;
    }
    if (held == g_guard_held) return 0;
    uint64_t z = player_ent(), back = 0; uint32_t H = 0; rd(z + 0x9c, &H, 4);
    int pi = ped_of_arch(ent_arch(z));
    LOG("%s autosave guard: the game wants to save (held %u times, %lds after the last return) - bringing %s back for it\n", hms(), held - g_guard_held,
        g_last_return ? (long)(time(NULL) - g_last_return) : -1L, core_name(st));
    time_t hold_at = time(NULL);
    if (!nc_live()) { g_nc_pin = g_phone_sid ? g_phone_sid : NC_ANY; LOG("autosave guard: phone closed - calls on script %u\n", g_phone_sid); }
    say("Saving: %s is back for the save...", core_name(st));
    int r = -1; time_t t0 = time(NULL);
    g_nc_wait_ms = 4000;   /* the game paused (a pause-menu save) serves no calls: don't sit on 20 s timeouts */
    while (r && time(NULL) - t0 < 15) {
        r = save_out(st, z, &back);
        if (r) { int c2, s2; c2 = core_who(&s2); if (c2 == st && (back = find_protag(st))) { park(z); remove(STATEF); r = 0; } else msleep(500); }
    }
    g_nc_wait_ms = 20000;
    if (r) {   /* never leave saving blocked: let it through, and say so */
        g_nc_pin = 0; guard_disarm();
        LOG("autosave guard: couldn't bring %s back in 15 s - releasing the save\n", core_name(st));
        say("Couldn't bring %s back (paused?) - the game saved with the stand-in. Switch back before saving from the menu.", core_name(st));
        return 1;
    }
    guard_disarm();
    /* the save runs now; then wait until the queue has stayed empty 5 s (chained saves), at most 120 s in all */
    time_t ts = time(NULL), quiet = 0;
    while (time(NULL) - ts < 120) {
        if (saveq_count()) quiet = 0; else if (!quiet) quiet = time(NULL); else if (time(NULL) - quiet >= 5) break;
        msleep(250);
    }
    LOG("%s autosave guard: save %s after %lds\n", hms(), saveq_count() ? "still running" : "done", (long)(time(NULL) - ts));
    int busy = g_last_return && hold_at - g_last_return < 90;   /* the game asked again soon after the last return */
    if (pi < 0 || busy) {
        g_nc_pin = 0; g_last_return = 0;
        delete_ped(z);
        if (busy) LOG("%s autosave guard: another save within 90 s of the last return - staying %s\n", hms(), core_name(st));
        say(busy ? "The game keeps saving - staying %s for now. Become again in a minute." : "Saved as %s (couldn't tell which stand-in to bring back)", core_name(st));
        return 1;
    }
    {   /* after a pause-menu save the menu is usually still open and the game serves no calls: wait for it */
        uint64_t o[3]; int live = 0; time_t tw = time(NULL);
        g_nc_wait_ms = 2000;
        while (time(NULL) - tw < 600 && !(live = !nc("PLAYER_PED_ID", H_PLAYERPED, 0, NULL, o))) msleep(1000);
        g_nc_wait_ms = 20000;
        if (!live) {
            g_nc_pin = 0; g_last_return = 0;
            LOG("%s autosave guard: the game served no calls for 10 min - staying %s\n", hms(), core_name(st));
            say("Saved as %s. %s couldn't come back (the game was paused) - Become again.", core_name(st), PEDS[pi].name);
            return 1;
        }
        if (time(NULL) - tw > 2) LOG("%s autosave guard: the game answers again after %lds\n", hms(), (long)(time(NULL) - tw));
    }
    r = save_in(st, z, H, pi, back);   /* re-arms */
    g_nc_pin = 0;
    g_last_return = r ? 0 : time(NULL);
    if (r) { delete_ped(z); say("Saved as %s - couldn't bring %s back", core_name(st), PEDS[pi].name); }
    else say("Saved as %s - you're %s again", core_name(st), PEDS[pi].name);
    return 1;
}
int core_guard_service(void) {
    if (find_game() <= 0 || !game_supported()) return 0;
    looks_load();
    int st, who = core_who(&st);
    if (!g_guard_armed && who != CH_ZACH && who != CH_NONE) asblock_off();   /* an earlier run left requests turned away */
    if (!g_guard_armed && g_guard_on && who == CH_ZACH) { if (!saveq_blocking() && !guard_arm()) LOG("autosave guard: armed for the stand-in already in play\n"); return 0; }
    int r = guard_service();
    if (r) looks_save();
    return r;
}

static int do_action(int action, int standin, int arg);
int core_do(int action, int standin, int arg) {
    if (find_game() <= 0) { say("The game isn't running"); return -1; }
    if (!game_supported()) { say("%s", g_game_why); return -1; }
    looks_load();
    int r = do_action(action, standin, arg);
    looks_save();
    return r;
}
static int do_action(int action, int standin, int arg) {
    int st, cur = core_who(&st);
    switch (action) {
    case CH_LUCIA: return to_protag(CH_LUCIA);
    case CH_JASON: return to_protag(CH_JASON);
    case CH_ZACH: return to_model(core_ped_find("Zach"), standin);
    case CORE_BECOME: return to_model(arg, standin);
    case CORE_COPYNEAR: return look_copy(arg & 0xffff, arg >> 16);
    case CORE_COPYPED: return dress_as(arg & 0xffff, arg >> 16);
    case CORE_RESET: return look_reset();
    case CORE_CLEANUP: return cleanup();
    case CORE_DEFAULT: {   /* back to normal: the real protagonist, their own look / walk / height, no spare peds */
        if (cur == CH_NONE) { say("Can't tell who you are right now"); return -1; }
        int me = cur == CH_ZACH ? st : cur;
        if (cur == CH_ZACH && to_protag(st)) return -1;   /* (it says why) */
        int r = look_reset();
        cleanup();
        say(r ? "You are %s, but the look couldn't be restored" : "Back to normal: %s with their own look", core_name(me));
        return r;
    }
    case CORE_NEXT:
        if (cur == CH_LUCIA) return to_protag(CH_JASON);
        if (cur == CH_JASON) return to_model(core_ped_find("Zach"), standin);
        return to_protag(CH_LUCIA);
    }
    return -1;
}

int find_game(void) {
    pid = find();
    return pid;
}
void core_init(FILE *log) { g = log; g_nc_idle = core_guard_beat; g_nc_autopin = autopin; }
