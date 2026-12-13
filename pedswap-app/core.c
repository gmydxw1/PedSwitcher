// PedSwitcher uses the current protagonist's own look and height natives, and the game's own walk lookup.
// A temporary donor never gets a story link or becomes the player.
#define PEDCORE_LIB
#include <errno.h>
#include <stdarg.h>
#include <sys/file.h>
#include "main.c"
#include "core.h"
int core_fb_ok(void) { return fb_ctl() != 0; }
#include "peds.h"
#include "cats.h"
#include "sid.h" /* the script-id cave (../pedswap/sid.asm) */
#include "model.h" /* models by ID (../pedswap/model.asm): any ped, not only those with a character key */

#define K_JASON 0x072b3ff4u /* character-link keys read live */
#define K_LUCIA 0xd058819fu
#define M_JASON 0xFBF1DAE41545B75Dull /* model IDs */
#define M_LUCIA 0x6B13B6B43F959856ull
#define H_DELETE_PED 0x7033B20ull
#define H_CLAIM 0x6F6B500ull
#define H_OWNED 0x6F6EA10ull /* [P] -> owned by this script */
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
static uint64_t protag_arch(int c) { return arch_of_model(c == CH_JASON ? M_JASON : M_LUCIA); }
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
static char g_game_why[128];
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

static int ready(void) {
    uint64_t was = game_start;
    int last = pid;
    pid = find();
    if (pid != last || game_start != was) {
        g_game_pid = -1;
        memset(g_parch, 0, sizeof g_parch);
        memset(g_place, 0, sizeof g_place);
    }
    if (pid <= 0 || !game_start) { say("Can't identify this game session"); return 0; }
    if (!game_supported()) { say("%s", g_game_why); return 0; }
    g_ctl = fb_ctl();
    if (!g_ctl) { say("Needs FruitBasket 0.2.3 or newer"); return 0; }
    return 1;
}

static int ent_pos(uint64_t e, float xyz[3]) {
    int16_t c[2];
    if (rd(e + 0x70, xyz, 12) || rd(e + 0x7c, c, 4)) return -1;
    xyz[0] += 32.0f * c[0]; xyz[1] += 32.0f * c[1];
    return __builtin_isfinite(xyz[0]) && __builtin_isfinite(xyz[1]) && __builtin_isfinite(xyz[2]) ? 0 : -1;
}
static int pool(uint64_t addr, uint64_t hdr[6]) {
    uint64_t p;
    return !rd(addr, &p, 8) && p && !rd(p, hdr, 48) && hdr[0] && hdr[4] && (uint32_t)hdr[5] &&
           (hdr[1] >> 32) && (hdr[1] >> 32) <= 0x20000;
}
/* 1 exact live handle, 0 retired generation, -1 unknown. A failed read never confirms deletion. */
static int resolve(uint32_t h, struct ped *out) {
    uint64_t hdr[6];
    uint32_t i = h & 0x1ffff, fl, actual;
    uint8_t t;
    if ((h & 0x3e0000) != 0x60000 || i == 0x1ffff || !pool(0xEB99518ull, hdr) || i >= (hdr[1] >> 32)) return -1;
    uint32_t stride = (uint32_t)hdr[1], mask = (uint32_t)hdr[5];
    if (stride < 0xa0 || stride > 0x400 || rd(hdr[4] + 4ull * i, &fl, 4)) return -1;
    if ((fl & mask) != mask || ((fl >> 17) & 0x3ff) != (h >> 22)) return 0;
    uint64_t e = hdr[0] + (uint64_t)i * stride, arch = ent_arch(e);
    if (!arch || rd(e + 0x30, &t, 1) || t != 3 || rd(e + 0x9c, &actual, 4) || actual != h) return -1;
    *out = (struct ped){e, arch, h};
    return 1;
}
static int same_ped(struct ped a, struct ped b) {
    return a.handle && a.handle == b.handle && a.ent == b.ent && a.arch == b.arch;
}
static int live(struct ped p) {
    struct ped now;
    return resolve(p.handle, &now) == 1 && same_ped(now, p);
}
static int protagonist(struct ped p) {
    if (!p.ent || p.ent != player_ent() || !live(p)) return CH_NONE;
    int c = ch_of_key(ent_key(p.ent));
    return c && p.arch == protag_arch(c) ? c : CH_NONE;
}
static int other(struct ped p) {
    uint64_t pl = player_ent();
    return pl && pl != p.ent && live(p);
}

#define NEARMAX 16
int core_refresh(struct action *current, struct nearby *list, int max, char *name, int size) {
    snprintf(name, size, "-");
    if (!ready()) return 0;
    uint64_t pl = player_ent(), hdr[6];
    uint32_t h;
    struct ped player;
    if (!pl || rd(pl + 0x9c, &h, 4) || resolve(h, &player) != 1 || player.ent != pl) return 0;
    int c = protagonist(player);
    if (!c) { snprintf(name, size, "someone else"); return 0; }
    current->pid = pid; current->start = game_start; current->player = player;
    snprintf(name, size, "%s", c == CH_JASON ? "Jason" : "Lucia");
    if (max > NEARMAX) max = NEARMAX;
    if (max <= 0 || !pool(0xEB99518ull, hdr)) return 0;
    float dist[NEARMAX], me[3];
    int n = 0;
    if (ent_pos(pl, me)) return 0;
    uint32_t stride = (uint32_t)hdr[1], cnt = (uint32_t)(hdr[1] >> 32), mask = (uint32_t)hdr[5];
    if (stride < 0xa0 || stride > 0x400 || !cnt || cnt > 0x20000) return 0;
    uint8_t *all = malloc((size_t)cnt * stride);
    uint32_t *fl = malloc((size_t)cnt * 4);
    if (all && fl && !rd(hdr[0], all, (size_t)cnt * stride) && !rd(hdr[4], fl, (size_t)cnt * 4))
        for (uint32_t i = 0; i < cnt; i++) {
            uint8_t *e = all + (size_t)i * stride;
            uint64_t ea = hdr[0] + (uint64_t)i * stride;
            if ((fl[i] & mask) != mask || e[0x30] != 3 || ea == pl) continue;
            float q[3]; int16_t c[2];
            memcpy(q, e + 0x70, 12); memcpy(c, e + 0x7c, 4);
            q[0] += 32.0f * c[0]; q[1] += 32.0f * c[1];
            float dx = q[0] - me[0], dy = q[1] - me[1], dz = q[2] - me[2], d = sqrtf(dx * dx + dy * dy + dz * dz);
            uint32_t handle; uint64_t arch;
            memcpy(&handle, e + 0x9c, 4); memcpy(&arch, e + 0x20, 8);
            if (!__builtin_isfinite(d) || d > 60.0f || (n == max && d >= dist[n - 1]) || !arch || !handle) continue;
            int k = n < max ? n++ : n - 1;
            for (; k > 0 && dist[k - 1] > d; k--) { dist[k] = dist[k - 1]; list[k].ped = list[k - 1].ped; }
            dist[k] = d; list[k].ped = (struct ped){ea, arch, handle};
        }
    free(all); free(fl);
    for (int k = 0; k < n; k++) {
        uint64_t A = list[k].ped.arch;
        int i = ped_of_arch(A);
        const char *nm = A == protag_arch(CH_JASON) ? "Jason" : A == protag_arch(CH_LUCIA) ? "Lucia" : i >= 0 ? PEDS[i].name : "Someone";
        snprintf(list[k].label, 48, "%s \xc2\xb7 %d m", nm, (int)(dist[k] + 0.5f));
    }
    return n;
}

/* Only one outstanding donor. Old address-only files carry no proof of creation. */
#ifndef REC_DIR
#define REC_DIR "/data/pedswap"
#endif
#define REC_FILE REC_DIR "/recovery-v2.bin"
struct donor {
    struct ped ped;
    uint64_t ref[2];
    uint32_t ticket, sid, verified;
};
struct recovery {
    uint32_t version, pid;
    uint64_t start;
    struct donor donor;
    struct ped player;
    uint32_t original, edit;
    float height;
    uint32_t walk;   /* version 3: the walk to put back (0: unchanged). Sits in version 2's padding. */
};
_Static_assert(sizeof(struct recovery) == 112, "the recovery file keeps its size");
static int save_record(const struct recovery *r) {
    FILE *f = fopen(REC_FILE ".new", "wb");
    if (!f) return -1;
    int ok = fwrite(r, sizeof *r, 1, f) == 1 && !fflush(f) && !fsync(fileno(f));
    if (fclose(f) || !ok || rename(REC_FILE ".new", REC_FILE)) { remove(REC_FILE ".new"); return -1; }
    return 0;
}
static int load_record(struct recovery *r) {
    FILE *f = fopen(REC_FILE, "rb");
    if (f) {
        int ok = fread(r, sizeof *r, 1, f) == 1 && fgetc(f) == EOF && !ferror(f);
        fclose(f);
        if (!ok || (r->version != 2 && r->version != 3)) return -1;
        if (r->version == 2) { r->version = 3; r->walk = 0; }
        if (r->pid == (uint32_t)pid && r->start == game_start) return 0;
    } else if (errno != ENOENT) return -1;
    *r = (struct recovery){.version = 3, .pid = pid, .start = game_start, .original = NOSTAGE, .edit = NOSTAGE};
    return 0;
}
static int persist(const struct recovery *r) {
    if (!save_record(r)) return 0;
    say("Can't save recovery data");
    return -1;
}

static int player_ref(uint64_t P[2]) {
    uint64_t o[3];
    if (nc("PLAYER_PED_ID", H_PLAYERPED, 0, NULL, o) || (!o[0] && !o[1])) return -1;
    P[0] = o[0]; P[1] = o[1];
    return 0;
}
static uint32_t script_id(void) {
    uint64_t at = cave_place("ps.sid", sid_bin_len, SID_CAVE), o[3];
    if (cave_put("script-id", at, sid_bin, sid_bin_len, rebuild_old_bin, sizeof rebuild_old_bin) ||
        nc("script id", at, 0, NULL, o)) return 0;
    return (uint32_t)o[0];
}
static int ref_of(struct ped p, uint64_t ref[2]) {
    uint64_t a[3] = {p.ent, p.arch, p.handle}, o[3];
    if (!other(p) || ensure_cave() || nc("ref", G_MKREF, 3, a, o) || o[2] != 1 || !o[0] || !other(p)) return -1;
    ref[0] = o[0]; ref[1] = o[1];
    return 0;
}
static int owned(const struct donor *d) {
    uint64_t ref[2], o[3], player[2];
    return d->ticket && d->ticket != UINT32_MAX && d->sid && d->sid == script_id() &&
           !ref_of(d->ped, ref) && !memcmp(ref, d->ref, sizeof ref) &&
           !player_ref(player) && memcmp(player, ref, sizeof ref) &&
           !nc("donor owned?", H_OWNED, 2, ref, o) && o[0] == 1 && other(d->ped);
}
static uint64_t delete_ref(void) {
    int st;
    uint64_t addr = fb_data_alloc("ps.delref", 16, &st);
    return fb_game_pid() == pid ? addr : 0;
}
static int cleanup(struct recovery *r) {
    struct donor *d = &r->donor;
    struct ped p;
    if (!d->ticket) { say("No tracked donor"); return 0; }
    int alive = resolve(d->ped.handle, &p);
    if (alive == 1 && same_ped(p, d->ped)) {
        uint64_t a = delete_ref(), o[3];
        if (!d->verified || !a || !owned(d) || wr(a, d->ref, sizeof d->ref) || !other(d->ped) ||
            nc("DELETE_PED", H_DELETE_PED, 1, &a, o)) goto unresolved;
        for (int k = 0; k < 8 && alive == 1; k++) { msleep(125); alive = resolve(d->ped.handle, &p); }
    }
    if (alive != 0) goto unresolved;
    LOG("donor %#x gone\n", d->ped.handle);
    *d = (struct donor){0};
    if (persist(r)) return -1;
    return 0;
unresolved:
    LOG("donor %#x unresolved, keeping record\n", d->ped.handle);
    say("Couldn't confirm donor removal. Try Remove leftover peds again.");
    return -1;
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
/* The live peds of archetype A, except the player: their handles (at most max). -1 if the pool can't be read. */
static int peds_of(uint64_t A, uint32_t *out, int max, const float at[3], float *dist) {
    uint64_t hdr[6], player = player_ent();
    if (!pool(0xEB99518ull, hdr)) return -1;
    uint32_t stride = (uint32_t)hdr[1], cnt = hdr[1] >> 32, mask = (uint32_t)hdr[5];
    if (stride < 0xa0 || stride > 0x400) return -1;
    uint8_t *all = malloc((size_t)cnt * stride);
    uint32_t *fl = malloc((size_t)cnt * 4);
    int n = -1;
    if (all && fl && !rd(hdr[0], all, (size_t)cnt * stride) && !rd(hdr[4], fl, (size_t)cnt * 4)) {
        n = 0;
        for (uint32_t i = 0; i < cnt && n < max; i++) {
            uint8_t *e = all + (size_t)i * stride;
            uint64_t arch;
            memcpy(&arch, e + 0x20, 8);
            if ((fl[i] & mask) != mask || e[0x30] != 3 || arch != A || hdr[0] + (uint64_t)i * stride == player) continue;
            memcpy(&out[n], e + 0x9c, 4);
            if (dist) {
                float px, py, pz; int16_t cx, cy;
                memcpy(&px, e + 0x70, 4); memcpy(&py, e + 0x74, 4); memcpy(&pz, e + 0x78, 4);
                memcpy(&cx, e + 0x7C, 2); memcpy(&cy, e + 0x7E, 2);
                px += 32.0f * cx; py += 32.0f * cy;
                dist[n] = sqrtf((px - at[0]) * (px - at[0]) + (py - at[1]) * (py - at[1]) + (pz - at[2]) * (pz - at[2]));
            }
            n++;
        }
    }
    free(all); free(fl);
    return n;
}
#define PEDS_MAX 256
/* The ped our spawn made: of archetype A, not there before the spawn, within 25 m of where we asked. 1 found (exactly
 * one), 0 not yet, -1 can't tell (unreadable, or more than one new candidate: never guess). */
static int spawned_ped(uint64_t A, const uint32_t *before, int nb, const float at[3], struct ped *out) {
    static uint32_t now[PEDS_MAX]; static float dist[PEDS_MAX];
    int n = peds_of(A, now, PEDS_MAX, at, dist), found = 0;
    if (n < 0) return -1;
    uint32_t h = 0;
    for (int i = 0; i < n; i++) {
        int old = 0;
        for (int k = 0; k < nb && !old; k++) old = before[k] == now[i];
        if (old || dist[i] > 25.0f) continue;
        h = now[i]; found++;
    }
    if (found > 1) { LOG("%d new peds of that model nearby, not guessing\n", found); return -1; }
    if (!found) return 0;
    struct ped p;
    if (resolve(h, &p) != 1 || p.arch != A) return 0;
    *out = p;
    return 1;
}
static int spawn_model(struct recovery *r, int i, struct ped player, const uint64_t P[2]) {
    uint32_t idx;
    struct donor d = {0};
    struct mdl M = {PEDS[i].id, 0, 0};
    uint64_t o[3];
    float pos[3];
    if (model_index(M.id, &idx) || ensure_cave() || !delete_ref() || !(d.sid = script_id())) return -1;
    M.cave = !ensure_model();
    if (!M.cave && model_key(M.id, &M.key)) return -1;
    if (model_req(&M, 0, o)) return -1;
    int result = -1, loaded = 0;
    for (int k = 0; k < 30; k++) {
        if (model_req(&M, 1, o)) break;
        if (o[0] & 0xff) { loaded = 1; break; }
        msleep(500);
    }
    uint64_t arch = loaded ? archetype(idx) : 0;
    if (!arch || !protagonist(player) || ent_pos(player.ent, pos) || nc("heading", H_HEADING, 2, P, o)) goto release;
    float hd = f32(o[0]), x = pos[0] - 2.0f * sinf(hd), y = pos[1] + 2.0f * cosf(hd);
    if (!(fabsf(x) < 32768 && fabsf(y) < 32768 && fabsf(pos[2]) < 32768)) goto release;
    static uint32_t before[PEDS_MAX];
    float at[3] = {x, y, pos[2]};
    int nb = peds_of(arch, before, PEDS_MAX, NULL, NULL);
    if (nb < 0 || nb >= PEDS_MAX) goto release;
    uint64_t args[4] = {idx, bits(x), bits(y), bits(pos[2])};
    if (nc("spawn", g_cave, 4, args, o)) goto release;
    d.ticket = (uint32_t)o[2];
    if (!d.ticket || d.ticket == UINT32_MAX) goto release;
    for (int k = 0; k < 40; k++) {
        int done = spawned_ped(arch, before, nb, at, &d.ped);
        if (done < 0) break;
        if (done > 0) {
            if (ref_of(d.ped, d.ref) || d.sid != script_id() || !other(d.ped)) break;
            r->donor = d;
            if (persist(r)) { r->donor = (struct donor){0}; goto release; }
            uint64_t claim[4] = {d.ref[0], d.ref[1], 1, 0}; /* no takeover */
            if (!other(d.ped) || nc("claim donor", H_CLAIM, 4, claim, o) || !owned(&d)) goto release;
            r->donor.verified = 1;
            if (persist(r)) goto release;
            LOG("donor ticket %#x handle %#x owned\n", d.ticket, d.ped.handle);
            g_parch[i] = arch;
            result = 0;
            goto release;
        }
        msleep(250);
    }
    LOG("spawn ticket %#x: new ped not found, leaving peds alone\n", d.ticket);
release:
    if (model_req(&M, 2, o)) { say("Couldn't confirm model release"); return -1; }
    return result;
}

static uint64_t comp_of(uint64_t e, uint32_t slot) {
    uint32_t h, stride; uint64_t arr, pools, base, mul; uint16_t c;
    if (rd(e + 0x9c, &h, 4) || (h & 0x3e0000) != 0x60000 ||
        rd(0xE0ECE4Cull, &stride, 4) || slot >= stride || rd(0xE0ECE58ull, &arr, 8) || !arr ||
        rd(0xE0ECE68ull, &pools, 8) || !pools || rd(arr + 2ull * ((h & 0x1ffff) * stride + slot), &c, 2) ||
        c == 0xffff || rd(pools + 16ull * slot, &base, 8) || !base ||
        rd(pools + 16ull * slot + 8, &mul, 8) || !mul) return 0;
    return base + c * mul;
}
static int look_req(uint64_t e, uint64_t *K, uint32_t *T) {
    uint64_t C, lp = 0, L = 0; uint32_t nl = 0;
    *K = 0; *T = 0;
    if (!(C = comp_of(e, 7))) return -1;
    if (rd(C + 0x154, &nl, 4) || rd(C + 0x158, &lp, 8) || nl < 1 || !lp || rd(lp, &L, 8) || !L) return -1;
    if (rd(L + 0x3e0, K, 8) || rd(L + 0x3e8, T, 4)) return -1;
    return *K ? 0 : -1;
}
/* worn pieces: category and item|variant<<32 */
static int pieces(uint64_t e, uint32_t *cat, uint64_t *pair, int max) {
    uint64_t C; uint32_t np = 0; int n = 0;
    if (!(C = comp_of(e, 7))) return -1;
    if (rd(C + 0x160, &np, 4) || !np || np > (uint32_t)max) return -1;
    for (uint32_t i = 0; i < np && n < max; i++) {
        uint64_t pg = 0, r0 = 0, r1 = 0, pr = 0; uint32_t c = 0;
        if (rd(C + 0x168 + 8ull * (i / 3), &pg, 8) || !pg) return -1;
        uint64_t row = pg + 0x28ull * (i % 3);
        if (rd(row, &r0, 8) || rd(row + 8, &r1, 8) || !r0 || !r1 || rd(r0 + 0x54, &c, 4) || rd(r1, &pr, 8)) return -1;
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
           part == PART_HEIGHT ? "height" : part == PART_WALK ? "walk" : "whole look";
}
static int part_match(int part, uint32_t c, int in_both) { int p = part_of(c, in_both); return part == PART_NONHEAD ? p != PART_HEAD : p == part; }
static int stage_valid(uint32_t h) {
    uint32_t gen = 0;
    if ((h & 0xffff) == 0xffff || rd(STAGE(h) + 0x78, &gen, 4)) return 0;
    return (gen & 0xffff) == (h >> 16);
}
static int stage_free(uint32_t h) {
    uint64_t a = h, o[3];
    if (h == NOSTAGE) return 0;
    if (!stage_valid(h) || nc("stage release", H_STAGE_FREE, 1, &a, o)) {
        LOG("couldn't confirm release of stage %#x\n", h);
        return -1;
    }
    return 0;
}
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
static int stage_request(uint32_t h, uint64_t q[2]) {
    q[1] = 0;
    return !stage_valid(h) || rd(STAGE(h), q, 8) || !q[0] || rd(STAGE(h) + 8, q + 1, 4) ? -1 : 0;
}
static int finalize(uint32_t h, uint64_t q[2]) {
    uint64_t a = h, o[3];
    if (!stage_valid(h) || ensure_final() || nc("finalize", g_final_cave, 1, &a, o) || !(o[0] & 0xff) ||
        stage_request(h, q)) return -1;
    return 0;
}
static int look_ready(const uint64_t q[2]) {
    uint64_t o[3];
    for (int k = 0; k < 60; k++) {
        if (nc("look ready?", H_LOOK_READY, 2, q, o)) return -1;
        if (o[0] & 0xff) return 0;
        msleep(250);
    }
    return -1;
}
static int still_player(struct ped p, const uint64_t P[2]) {
    uint64_t now[2];
    return !player_ref(now) && !memcmp(now, P, sizeof now) && protagonist(p);
}
/* A timed out setter can still take effect. Keep Reset available once dispatched. */
static int g_edit_sent;
static int apply(struct recovery *r, const uint64_t P[2], const uint64_t q[2]) {
    uint64_t a[5] = {P[0], P[1], q[0], q[1], 0}, o[3];
    if (look_ready(q) || !still_player(r->player, P) || !stage_valid(r->original)) {
        say("The look or character is no longer ready");
        return -1;
    }
    g_edit_sent = 1;
    if (nc("apply look", H_LOOK_APPLY, 5, a, o) || !(o[0] & 0xff)) {
        say("Couldn't apply the look");
        return -1;
    }
    for (int k = 0; k < 20; k++) {
        uint64_t K; uint32_t T;
        if (!protagonist(r->player)) break;
        if (!look_req(r->player.ent, &K, &T) && K == q[0] && T == q[1] && still_player(r->player, P)) {
            LOG("look verified %#llx/%#x\n", (unsigned long long)K, T);
            return 0;
        }
        msleep(250);
    }
    say("Couldn't verify the look. Use Back to my own look to retry.");
    return -1;
}
/* Build and check Reset before the first edit. Never replace a missing original with an edited look. */
static int keep_orig(struct recovery *r, const uint64_t P[2]) {
    uint64_t q[2];
    if (r->original != NOSTAGE) {
        if (!stage_request(r->original, q) && !look_ready(q)) return 0;
    } else {
        uint32_t h = stage_player(P);
        if (h != NOSTAGE && !finalize(h, q) && !look_ready(q) && still_player(r->player, P)) {
            r->original = h;
            if (!persist(r)) { LOG("original look ready %#x\n", h); return 0; }
            r->original = NOSTAGE;
        }
        stage_free(h);
    }
    say("Can't keep your original look. Nothing changed.");
    return -1;
}
static int release_edit(struct recovery *r) {
    if (r->edit == NOSTAGE) return 0;
    if (stage_free(r->edit)) { say("Couldn't release the edited look"); return -1; }
    r->edit = NOSTAGE;
    return persist(r);
}
static int look_from(struct recovery *r, const uint64_t P[2], struct ped d, int part) {
    uint64_t q[2] = {0}, pl = r->player.ent;
    if (!other(d)) { say("That ped is gone"); return -1; }
    if (part == PART_WHOLE) {
        uint32_t T;
        if (look_req(d.ent, q, &T) || !other(d)) { say("Can't read their look"); return -1; }
        q[1] = T;
        return apply(r, P, q);
    }
    static uint32_t pc[128], dc[128];
    static uint64_t pp[128], dp[128];
    int np = pieces(pl, pc, pp, 128), nd = pieces(d.ent, dc, dp, 128);
    if (np < 0 || nd < 0 || !other(d) || !still_player(r->player, P)) { say("Can't read the looks"); return -1; }
    uint32_t h = stage_player(P);
    if (h == NOSTAGE) { say("No free look slot"); return -1; }
    r->edit = h;
    if (persist(r)) { stage_free(h); r->edit = NOSTAGE; return -1; }
    uint64_t args[2] = {h}, o[3];
    int result = -1, changed = 0;
    for (int i = 0; i < np; i++) {
        if (!part_match(part, pc[i], has_cat(dc, nd, pc[i]))) continue;
        changed = 1; args[1] = (uint32_t)pp[i];
        if (nc("stage remove", H_STAGE_RM, 2, args, o) || !(o[0] & 0xff)) goto failed;
    }
    for (int i = 0; i < nd; i++) {
        if (!part_match(part, dc[i], has_cat(pc, np, dc[i]))) continue;
        changed = 1; args[1] = dp[i];
        if (nc("stage add", H_STAGE_ADD, 2, args, o) || !(o[0] & 0xff)) goto failed;
    }
    if (!changed || finalize(h, q)) goto failed;
    result = apply(r, P, q);
    goto out;
failed:
    say("Couldn't build the new look");
out:
    return release_edit(r) ? -1 : result;
}

#define H_HEIGHT_PRESET 0x6FAD9A0ull /* [P,code] argc 3 -> bool */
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
    uint8_t seen[256] = {0};
    for (uint32_t i = 0; i < n; i++) {
        float fct; uint8_t c;
        if (rd(rows + 16ull * i + 8, &fct, 4) || rd(rows + 16ull * i + 0xC, &c, 1)) return -1;
        if (seen[c]) continue; /* the game takes the first row for that code */
        seen[c] = 1;
        if (!(fct > 0)) continue;
        float dd = fct > want ? fct - want : want - fct;
        if (dd < best) { best = dd; *code = c; *got = fct; }
    }
    return best < 1e9f ? 0 : -1;
}
static float base_scale(uint64_t e) { uint64_t B = comp_of(e, 0x22); float f = 0; if (B) rd(B + 0x30, &f, 4); return f; }
static int set_scale(struct ped p, const uint64_t P[2], float want, int restoring) {
    uint64_t o[3]; int code; float got;
    if (!(want > 0) || preset_code(p.ent, want, &code, &got) || (restoring && got != want) || !still_player(p, P)) {
        say("Couldn't match that height"); return -1;
    }
    uint64_t a[3] = {P[0], P[1], (uint64_t)code};
    g_edit_sent = 1;
    if (nc("height preset", H_HEIGHT_PRESET, 3, a, o) || !(o[0] & 0xff)) { say("The game refused that height"); return -1; }
    for (int k = 0; k < 20 && protagonist(p); k++) {
        if (base_scale(p.ent) == got) { LOG("height verified %.3f\n", got); return 0; }
        msleep(100);
    }
    say("Couldn't verify the height");
    return -1;
}
static int keep_height(struct recovery *r) {
    int code; float got;
    if (r->height > 0) return 0;
    float mine = base_scale(r->player.ent);
    if (!(mine > 0) || preset_code(r->player.ent, mine, &code, &got) || mine != got) {
        say("Can't restore your exact height"); return -1;
    }
    r->height = mine;
    return persist(r);
}
/* Walk: the base locomotion profile (slot 0x2C, walk-height.md). One checked write of the requested key, which the
 * game's own update looks up and installs, then a readback. Nothing puts it back later: a mission or cutscene may
 * bring the game's own walk back. Reset restores the saved walk, or asks the game to choose its default. */
#define LOCO_OWNER 0x1FD0
#define LOCO_WANT 0x2120
#define LOCO_PROFILE 0x2128
#define LOCO_DEFAULT 0x6239
static uint64_t loco(struct ped p) {
    uint64_t C = comp_of(p.ent, 0x2C), owner = 0;
    return C && !rd(C + LOCO_OWNER, &owner, 8) && owner == p.ent ? C : 0;
}
/* the walk p has settled on (asked for = in use, no default pending), or 0 */
static uint32_t walk_of(struct ped p) {
    uint64_t C = loco(p), A = 0; uint32_t want = 0, got = 0; uint8_t pending = 1;
    if (!C || rd(C + LOCO_WANT, &want, 4) || rd(C + LOCO_PROFILE, &A, 8) || !A || rd(A + 8, &got, 4) ||
        rd(C + LOCO_DEFAULT, &pending, 1) || pending || !want || want != got) return 0;
    return got;
}
#ifdef WALK_TRACE
/* test builds only: read-only samples of the walk selection while the player moves (walk-research.md) */
static uint32_t key_at(uint64_t ptr) { uint32_t k = 0; if (ptr) rd(ptr + 8, &k, 4); return k; }
static void walk_trace(const char *who, struct ped p, const uint64_t P[2], int samples) {
    for (int i = 0; i < samples; i++) {
        uint64_t C = loco(p), A = 0, Q = 0, T = 0, d1 = 0, d2 = 0, x1 = 0, x2 = 0, x3 = 0, A58 = 0, A70 = 0;
        if (!C) { LOG("trace %s: no locomotion\n", who); return; }
        uint64_t L = C + LOCO_OWNER;
        rd(C + LOCO_PROFILE, &A, 8); rd(C + 0x2138, &Q, 8); rd(C + 0x2150, &T, 8);
        rd(L + 0x4148, &d1, 8); rd(L + 0x41A0, &d2, 8); rd(L + 0x7F8, &x1, 8); rd(L + 0x6B8, &x2, 8);
        rd(C + 0x2688, &x3, 8);
        if (A) { rd(A + 0x58, &A58, 8); rd(A + 0x70, &A70, 8); }
        uint64_t o[3] = {0};
        if (P && i % 8 == 0) { uint64_t a[3] = {P[0], P[1], 0xD06FDE5Eu}; nc("desired type", 0x7062160ull, 3, a, o); }
        LOG("trace %s %d: A %#x Q %llx/%#x T %llx/%#x A58 %#x A70 %#x L4148 %#x L41A0 %#x L7F8 %llx L6B8 %llx C2688 %llx want %#llx\n",
            who, i, key_at(A), (unsigned long long)Q, key_at(Q), (unsigned long long)T, key_at(T), key_at(A58), key_at(A70),
            key_at(d1), key_at(d2), (unsigned long long)x1, (unsigned long long)x2, (unsigned long long)x3, (unsigned long long)o[0]);
        if (samples > 1) msleep(250);
    }
}
#endif
static int g_walk_same;   /* the last copy found the same walk already in use */
static int set_walk(struct ped p, const uint64_t P[2], uint32_t k) {
    uint64_t C = loco(p);
    uint32_t was = walk_of(p);
    if (!C || !was || !k || !still_player(p, P)) { say("Can't read your walk right now"); return -1; }
    if ((g_walk_same = was == k)) return 0;
    g_edit_sent = 1;
    if (wr(C + LOCO_WANT, &k, 4)) { say("Couldn't change the walk"); return -1; }
    for (int i = 0; i < 20 && protagonist(p); i++) {
        msleep(100);
        if (walk_of(p) == k && still_player(p, P)) {
            LOG("walk %#x -> %#x verified\n", was, k);
            return 0;
        }
    }
    uint32_t now = 0;   /* not taken: withdraw the request so the game keeps the old walk */
    if (loco(p) == C && !rd(C + LOCO_WANT, &now, 4) && now == k) wr(C + LOCO_WANT, &was, 4);
    LOG("walk %#x not taken (was %#x)\n", k, was);
    say("The game didn't take that walk");
    return -1;
}
static int keep_walk(struct recovery *r) {
    if (r->walk) return 0;
    if (!(r->walk = walk_of(r->player))) { say("Can't read your walk right now"); return -1; }
    return persist(r);
}
static int walk_reset(struct recovery *r, const uint64_t P[2]) {
    if (walk_of(r->player) == r->walk || !set_walk(r->player, P, r->walk)) return 0;
    uint64_t C = loco(r->player); uint8_t one = 1;   /* the game's own default choice, as when the ped is made */
    if (!C || !still_player(r->player, P) || wr(C + LOCO_DEFAULT, &one, 1)) return -1;
    LOG("walk: asked the game for its default\n");
    return 0;
}
static int look_reset(struct recovery *r, const uint64_t P[2]) {
    uint64_t q[2];
    if (r->original == NOSTAGE && !r->height && !r->walk) { say("No original saved for this character"); return -1; }
    if (r->original != NOSTAGE) {
        if (stage_request(r->original, q)) { say("Your original look is unavailable"); return -1; }
        if (apply(r, P, q)) return -1;
    }
    if (r->height && set_scale(r->player, P, r->height, 1)) return -1;
    if (r->walk && walk_reset(r, P)) { say("Couldn't put your walk back"); return -1; }
    if (stage_free(r->original)) { say("Couldn't release the original look"); return -1; }
    r->original = NOSTAGE; r->height = 0; r->walk = 0; r->player = (struct ped){0};
    if (persist(r)) return -1;
    say("Your own look is back");
    return 0;
}

static int copy(struct recovery *r, const struct action *a, const uint64_t P[2]) {
    struct ped d = a->donor;
    if (a->kind == CORE_COPYPED) {
        if (a->index < 0 || a->index >= NPEDS || spawn_model(r, a->index, a->player, P)) {
            if (!g_msg[0]) say("Couldn't confirm the new ped");
            return -1;
        }
        d = r->donor.ped;
        for (int k = 0; k < 40 && other(d); k++) {
            uint64_t K; uint32_t T;
            if (a->part == PART_HEIGHT ? base_scale(d.ent) > 0 : a->part == PART_WALK ? walk_of(d) != 0 :
                !look_req(d.ent, &K, &T)) break;
            msleep(250);
        }
    }
    float x[3], y[3];
    if (!other(d) || ent_pos(a->player.ent, x) || ent_pos(d.ent, y)) { say("That ped is gone"); return -1; }
    float dx = x[0] - y[0], dy = x[1] - y[1], dz = x[2] - y[2];
    if (dx * dx + dy * dy + dz * dz > 60 * 60 || !still_player(a->player, P)) {
        say("Pick someone nearby again"); return -1;
    }
    if (a->part == PART_HEIGHT) {
        float want = base_scale(d.ent);
        if (!other(d)) { say("That ped is gone"); return -1; }
        return set_scale(a->player, P, want, 0);
    }
    if (a->part == PART_WALK) {
        uint32_t k = walk_of(d);
        if (!k || !other(d)) { say("Couldn't read their walk"); return -1; }
#ifdef WALK_TRACE
        walk_trace("donor", d, NULL, 1);
        walk_trace("player before", a->player, P, 1);
#endif
        int rc = set_walk(a->player, P, k);
#ifdef WALK_TRACE
        if (!rc) walk_trace("player now", a->player, P, 1);
#endif
        return rc;
    }
    return look_from(r, P, d, a->part);
}
static int do_action(const struct action *a) {
    struct recovery r;
    uint64_t P[2];
    if (load_record(&r) || save_record(&r)) { say("Can't read or write recovery data"); return -1; }
    if (a->kind == CORE_CLEANUP) {
        int rc = cleanup(&r);
        if (!rc && !g_msg[0]) say("No leftover donor");
        return rc;
    }
    if (player_ref(P) || !protagonist(a->player)) { say("Switch back to Jason or Lucia first"); return -1; }
    if (r.player.ent && !same_ped(a->player, r.player)) { say("Reset the original character first"); return -1; }
    if (release_edit(&r)) return -1;
    if (a->kind == CORE_RESET) return look_reset(&r, P);
    if (a->kind != CORE_COPYPED && a->kind != CORE_COPYNEAR) { say("Stand-ins unavailable"); return -1; }
    if (a->kind == CORE_COPYPED && r.donor.ticket) { say("Remove the leftover ped first"); return -1; }
    if (a->kind == CORE_COPYNEAR && !other(a->donor)) { say("That ped is gone"); return -1; }
    int first = a->part == PART_HEIGHT ? !r.height : a->part == PART_WALK ? !r.walk : r.original == NOSTAGE;
    r.player = a->player;
    if (a->part == PART_HEIGHT ? keep_height(&r) : a->part == PART_WALK ? keep_walk(&r) : keep_orig(&r, P)) return -1;
    g_edit_sent = g_walk_same = 0;
    int rc = copy(&r, a, P);
    if (rc && first && !g_edit_sent) {
        if (a->part == PART_HEIGHT) r.height = 0;
        else if (a->part == PART_WALK) r.walk = 0;
        else if (!stage_free(r.original)) r.original = NOSTAGE;
        if (r.original == NOSTAGE && !r.height && !r.walk && r.edit == NOSTAGE) r.player = (struct ped){0};
        persist(&r);
    }
    if (a->kind == CORE_COPYPED && r.donor.ticket && cleanup(&r)) return -1;
    if (!rc && a->part == PART_WALK && g_walk_same) say("You already walk like them");
    else if (!rc) say("Copied their %s", part_name(a->part));
    return rc;
}
int core_do(const struct action *a) {
    g_msg[0] = 0;
    if (!ready()) return -1;
    if (a->pid != pid || a->start != game_start || !protagonist(a->player)) {
        say("The character changed. Pick again."); return -1;
    }
    if (mkdir(REC_DIR, 0700) && errno != EEXIST) { say("Can't create recovery folder"); return -1; }
    int lock = open(REC_DIR "/lock", O_CREAT | O_RDWR, 0600);
    if (lock < 0) { say("Can't open recovery folder"); return -1; }
    if (flock(lock, LOCK_EX | LOCK_NB)) { close(lock); say("Another PedSwitcher is busy"); return -1; }
    int rc = do_action(a);
    close(lock);
    LOG("action %d %s: %s\n", a->kind, rc ? "failed" : "done", g_msg);
    return rc;
}
void core_init(FILE *log) {
    g = log;
    LOG("Appearance only. Stand-ins unavailable, saving untouched.\n");
}
