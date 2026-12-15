#include "../core.c"
#include "../app.c"

/* Two identical peds. The ticket serial even matches the unrelated one's slot. */
#define PLAYER 0x1100
#define DONOR 0x1200
#define TWIN 0x1300
#define TICKET 0x460003
#define HANDLE 0x460002
#define SLOT 0x10001
static unsigned char mem[0x30000];
static uint64_t player = PLAYER, unreadable;
static int applies, claims, deletes, allocations, frees, requests, releases, change_t, survive, spawn_makes = 1;
static uint64_t refuse;
static int native_status, supported = 1, syms_ready = 1, missing, lookups, host_ok, game_ok;
static uint32_t caps = PH_CAP_NATIVE;
uint32_t phone_host_caps(void) { return caps; }
int phone_game_pid(void) { return pid; }
int phone_game_supported(void) { return supported; }
int phone_syms_ready(void) { return syms_ready; }
uint64_t phone_sym(const char *name) {
    lookups++;
    if (!strcmp(name, "PLAYER_PED_PTR")) return missing ? 0 : 0xE0DBCB0;
    return 100 + lookups;
}

static void put(uint64_t at, uint64_t val, size_t n) {
    assert(at + n <= sizeof mem);
    memcpy(mem + at, &val, n);
}
static int rd(uint64_t addr, void *buf, size_t len) {
    for (unsigned i = 0; i < sizeof GAME_SIG / sizeof *GAME_SIG; i++)
        if (addr == GAME_SIG[i].va) { memcpy(buf, GAME_SIG[i].b, len); return 0; }
    if (addr == unreadable) return -1;
    uint64_t value;
    switch (addr) {
    case 0xE95FC8C: value = 1; break;
    case 0xE95FC90: value = 0xb000; break;
    case 0xE0DBCB0: value = player; break;
    case 0xEB99518: value = 0x400; break;
    case 0xB5124C8: value = 0x500; break;
    case 0xE0ECE4C: value = 64; break;
    case 0xE0ECE58: value = 0x4000; break;
    case 0xE0ECE68: value = 0x5000; break;
    default:
        if (addr >= STAGE(0)) addr = 0xa000 + addr - STAGE(0);
        assert(addr + len <= sizeof mem);
        memcpy(buf, mem + addr, len);
        return 0;
    }
    memcpy(buf, &value, len);
    return 0;
}
/* walk: locomotion components at 0x10000 (player) and 0x18000 (donor), profiles at 0x2c000 (Jason) and 0x2c100 */
#define LOCO_P 0x10000
#define LOCO_D 0x18000
#define WALK_J 0x257E5BACu
#define WALK_Z 0xE39D5458u
static int walk_ignored, walk_writes;
static int wr(uint64_t addr, const void *buf, size_t len) {
    if (addr == LOCO_P + LOCO_WANT && len == 4) {   /* the game's update installs a known profile */
        uint32_t k; memcpy(&k, buf, 4); walk_writes++;
        put(addr, k, 4);
        if (!walk_ignored && (k == WALK_J || k == WALK_Z)) put(LOCO_P + LOCO_PROFILE, k == WALK_J ? 0x2c000 : 0x2c100, 8);
        return 0;
    }
    if (addr == LOCO_P + LOCO_DEFAULT && len == 1) {   /* the game picks the model's default walk */
        put(LOCO_P + LOCO_WANT, WALK_J, 4); put(LOCO_P + LOCO_PROFILE, 0x2c000, 8);
        return 0;
    }
    assert(addr == 0x900 && len == 16); /* app-owned deletion ref only */
    memcpy(mem + addr, buf, len);
    return 0;
}
int phone_native(uint64_t fn, const uint64_t *a, int argc, uint64_t o[3], unsigned flags) {
    assert(flags == PHONE_NATIVE_WAIT(20) || flags == (PHONE_NATIVE_WAIT(20) | PHONE_NATIVE_ANY_TIME));
    if (native_status) return native_status;
    memset(o, 0, 24);
    if (fn == refuse && (fn != 9 || a[1] == 1)) return 0;
    o[0] = 1;
    if (fn == H_PLAYERPED) { o[0] = player; o[1] = 17; }
    else if (fn == H_HEIGHT_PRESET) {
        assert(a[0] == PLAYER && a[2] < 2);
        memcpy(mem + 0xc130, mem + 0xb108 + 16 * a[2], 4);
    }
    else if (fn == H_STAGE_ALLOC) { o[0] = SLOT + allocations - frees; allocations++; }
    else if (fn == H_STAGE_FREE) { frees++; }
    else if (fn == H_LOOK_APPLY) {
        assert(a[0] == PLAYER && a[1] == 17 && a[2]);
        applies++;
        put(0x83e0, a[2], 8); put(0x83e8, a[3] ^ change_t, 4);
    }
    else if (fn == H_CLAIM) { assert(a[0] == DONOR && a[3] == 0); claims++; }
    else if (fn == H_DELETE_PED) {
        uint64_t ref[2]; memcpy(ref, mem + a[0], 16);
        assert(ref[0] == DONOR && ref[1] == 27 && player != DONOR);
        if (!survive) put(0x608, 0, 4);
        deletes++;
    }
    else if (fn == G_MKREF) { assert(argc == 3 && a[0] == DONOR && a[2] == HANDLE); o[0] = DONOR; o[1] = 27; o[2] = 1; }
    else if (fn == 8) { o[2] = TICKET; if (spawn_makes) put(0x608, 0x20001, 4); }
    else if (fn == 9) { requests += a[1] == 0; releases += a[1] == 2; }
    else assert(fn == H_STAGE_CAPT || fn == H_STAGE_RM || fn == H_STAGE_ADD || fn == H_LOOK_READY ||
                fn == H_OWNED || fn == H_HEADING || fn == SID_CAVE || fn == 7);
    return 0;
}
static void setup(void) {
    put(REG + 4, 1, 4); put(REG + 12, 1, 4); put(REG + 16, 0x200, 8); put(REG + 32, 0x300, 8);
    put(0x200, M_JASON, 8); put(0x300, 1, 4);
    put(0x400, 0x1000, 8); put(0x408, 0x100, 4); put(0x40c, 4, 4); put(0x420, 0x600, 8); put(0x428, 1, 4);
    put(0x500, 0x2000, 8); put(0x508, 0x600, 4); put(0x50c, 1, 4); put(0x520, 0x700, 8); put(0x528, 1, 4);
    put(0x700, 1, 4); put(0x2000, TICKET, 4); put(0x243c, 2, 4); put(0x25c2, 0x40, 1); put(0x25c4, HANDLE, 4);
    put(0xb01c, 2, 4); put(0xb020, 0xb100, 8);
    put(0xb108, 0x3f800000, 4); put(0xb118, 0x3f600000, 4); put(0xb11c, 1, 1);
    put(0x5220, 0xc000, 8); put(0x5228, 0x100, 8);
    put(0x40c4, 1, 2); put(0x4144, 2, 2);
    put(0xc130, 0x3f800000, 4); put(0xc230, 0x3f600000, 4);
    put(0x5070, 0x6000, 8); put(0x5078, 0x400, 8);
    put(0x5000 + 16 * 0x2C, LOCO_P, 8); put(0x5008 + 16 * 0x2C, 0x8000, 8);
    put(0x2c008, WALK_J, 4); put(0x2c108, WALK_Z, 4);
    put(LOCO_P + LOCO_OWNER, PLAYER, 8); put(LOCO_P + LOCO_WANT, WALK_J, 4); put(LOCO_P + LOCO_PROFILE, 0x2c000, 8);
    put(LOCO_D + LOCO_OWNER, DONOR, 8); put(LOCO_D + LOCO_WANT, WALK_Z, 4); put(LOCO_D + LOCO_PROFILE, 0x2c100, 8);
    for (int i = 1; i <= 3; i++) {
        put(0x4000 + 2 * (i * 64 + 0x2C), i == 3 ? 0xffff : i - 1, 2);
        int e = 0x1000 + i * 0x100, c = 0x6000 + i * 0x400, l = 0x7800 + i * 0x800;
        put(e + 0x20, i == 1 ? 100 : 200, 8); put(e + 0x30, 3, 1); put(e + 0x9c, 0x460000 + i, 4);
        put(0x600 + i * 4, 0x20001, 4); put(0x4000 + i * 128 + 14, i, 2);
        put(c + 0x154, 1, 4); put(c + 0x158, l - 8, 8); put(l - 8, l, 8);
        put(l + 0x3e0, 0x12340000 + i, 8); put(l + 0x3e8, 42, 4);
        put(c + 0x160, 1, 4); put(c + 0x168, l, 8); put(l, l + 0x100, 8); put(l + 8, l + 0x200, 8);
        put(l + 0x154, HEAD_CATS[0], 4); put(l + 0x200, 10 + i, 8);
        put(0xa000 + i * 128, 0x12340000 + i, 8); put(0xa008 + i * 128, 42, 4); put(0xa078 + i * 128, 1, 4);
    }
}
void phone_int(int i, int32_t v) {}
void phone_text(int i, const char *s) {}
void phone_require(int i, int met) { if (!i) host_ok = met; else if (i == APP_REQ_GAME) game_ok = met; }
void phone_pref_text(const char *key, char *buf, size_t n, const char *fallback) { snprintf(buf, n, "%s", fallback); }
int phone_pref_int(const char *key, int fallback) { return fallback; }
int phone_pref_set_int(const char *key, int value) { return 0; }
int phone_pref_set_text(const char *key, const char *value) { return 0; }
int phone_repeat(void) { return 0; }
const char *phone_dir(void) { return "."; }

int main(void) {
    char dir[] = "build/test.XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
    FILE *log = fopen("test.log", "w");
    assert(log); core_init(log);
    setup();
    struct action a = {.kind = CORE_COPYPED, .part = PART_WHOLE, .pid = pid, .start = game_start,
                       .player = {PLAYER, 100, 0x460001}, .donor = {DONOR, 200, HANDLE}};
    struct action reset = a, clean = a;
    reset.kind = CORE_RESET; clean.kind = CORE_CLEANUP;
    struct recovery r;
    struct ped p;
    (void)p;

    caps = 0; app_tick(0); assert(!host_ok);
    caps = PH_CAP_NATIVE; app_tick(0); assert(host_ok);
    supported = -1; assert(!ready() && !lookups);
    supported = 0; app_tick(0); assert(!game_ok && !ready() && !lookups);
    supported = 1; syms_ready = 0; assert(!ready() && !lookups);
    syms_ready = 1; missing = 1; assert(!ready() && !core_game_matches());
    show(); app_tick(0); assert(!game_ok);
    missing = 0; assert(!ready() && lookups == 1);
    running++; assert(ready() && core_game_matches() && lookups == 18);
    running--; assert(ready() && lookups == 35);
    show(); app_tick(0); assert(game_ok && lookups == 35);
    native_status = PHONE_NATIVE_TIMEOUT;
    assert(core_do(&a) && strstr(core_msg(), "keep the phone open") && !allocations);
    native_status = PHONE_NATIVE_OLDHOST;
    assert(core_do(&a) && strstr(core_msg(), "FruitBasket 0.2.9") && !allocations);
    native_status = 0;
    assert(core_do(&reset) && !applies);
    assert(!mkdir(REC_FILE ".new", 0700));
    assert(core_do(&a) && !allocations && !requests);
    assert(!rmdir(REC_FILE ".new"));
    refuse = H_STAGE_CAPT;
    assert(core_do(&a) && !requests && !applies && allocations == frees);
    refuse = 9;
    assert(core_do(&a) && requests == 1 && releases == 1 && !claims);
    refuse = 8;
    assert(core_do(&a) && requests == 2 && releases == 2 && !claims);
    refuse = 0;
    put(0x608, 0, 4); spawn_makes = 0; /* the spawn makes no ped */
    assert(core_do(&a) && !claims && !deletes && releases == 3 && allocations == frees);
    spawn_makes = 1;
    survive = 1;
    assert(core_do(&a) && claims == 1 && deletes == 1 && !load_record(&r) && r.donor.ticket == TICKET);
    survive = 0;
    refuse = H_OWNED;
    assert(core_do(&clean) && deletes == 1 && claims == 1);
    refuse = 0;
    player = DONOR;
    assert(cleanup(&r) && deletes == 1);
    player = 0;
    assert(cleanup(&r) && deletes == 1);
    player = PLAYER;
    unreadable = 0x608;
    assert(core_do(&clean) && deletes == 1 && !load_record(&r) && r.donor.ticket);
    unreadable = 0;
    r.donor.verified = 0;
    assert(cleanup(&r) && deletes == 1);
    r.donor.verified = 1;
    r.donor.ref[1]++;
    assert(cleanup(&r) && deletes == 1);
    put(0x608, 0x40001, 4); /* same address and model, new generation */
    assert(!core_do(&clean) && deletes == 1 && !load_record(&r) && !r.donor.ticket);
    assert(!core_do(&reset) && allocations == frees);
    put(0x608, 0x20001, 4);
    a.kind = CORE_COPYNEAR; a.part = PART_HEAD;
    int before = applies;
    refuse = H_STAGE_RM;
    assert(core_do(&a) && applies == before && allocations == frees);
    refuse = H_STAGE_ADD;
    assert(core_do(&a) && applies == before && allocations == frees);
    refuse = 0;
    change_t = 1;
    a.part = PART_WHOLE;
    assert(core_do(&a) && core_do(&reset) && !load_record(&r) && r.original != NOSTAGE);
    change_t = 0;
    assert(!core_do(&reset) && allocations == frees);
    a.part = PART_HEIGHT;
    put(0xc130, 0x3f820000, 4); /* no exact original preset */
    assert(core_do(&a) && base_scale(PLAYER) > 1.0f);
    put(0xc130, 0x3f800000, 4);
    assert(!core_do(&a) && base_scale(PLAYER) == 0.875f);
    refuse = H_HEIGHT_PRESET;
    assert(core_do(&reset) && !load_record(&r) && r.height == 1.0f);
    refuse = 0;
    assert(!core_do(&reset) && base_scale(PLAYER) == 1.0f);
    a.start++;
    assert(core_do(&a) && allocations == frees);
    a.start--;
    a.kind = CORE_COPYPED;
    put(0x608, 0, 4); /* each spawn makes the donor anew */
    for (int i = 0; i < 50; i++) {
        a.part = i % 2 ? PART_WHOLE : PART_HEAD;
        assert(!core_do(&a) && !core_do(&reset) && allocations == frees && requests == releases);
        assert(!load_record(&r) && !r.donor.ticket && r.original == NOSTAGE && r.edit == NOSTAGE);
    }
    assert(deletes == 51 && claims == 51 && live((struct ped){TWIN, 200, TICKET}));
    put(0x608, 0x20001, 4);
    g_started = 1; g_current = a; g_near_mode = 1; g_nnear = 1; g_src = 0; g_near[0].ped = a.donor;
    app_event(EV_PEDSWAP_WHOLE);
    g_near[0].ped.ent = TWIN;
    app_event(EV_PEDSWAP_RESET);
    assert(g_pending && g_busy && g_job.kind == CORE_COPYNEAR && g_job.donor.ent == DONOR);
    before = applies;
    assert(!pthread_create(&g_worker, NULL, worker, NULL));
    stop_worker();
    assert(!g_pending && !g_busy && applies == before + 1);
    assert(!core_do(&reset) && allocations == frees);

    struct action w = a;
    w.kind = CORE_COPYNEAR; w.part = PART_WALK; w.donor = (struct ped){DONOR, 200, HANDLE};
    assert(!core_do(&w) && walk_of(w.player) == WALK_Z && !load_record(&r) && r.walk == WALK_J);
    assert(!core_do(&w) && !strcmp(g_msg, "You already walk like them"));
    assert(!core_do(&reset) && walk_of(w.player) == WALK_J && !load_record(&r) && !r.walk && !r.player.ent);
    walk_ignored = 1;   /* the game doesn't take it: the request is withdrawn */
    assert(core_do(&w) && walk_of(w.player) == WALK_J && strstr(g_msg, "didn't take"));
    walk_ignored = 0;
    assert(!core_do(&reset) && !load_record(&r) && !r.walk);
    put(LOCO_P + LOCO_DEFAULT, 1, 1);   /* the game is still choosing: nothing is written */
    int writes = walk_writes;
    assert(core_do(&w) && walk_writes == writes && !load_record(&r) && !r.walk && !r.player.ent);
    put(LOCO_P + LOCO_DEFAULT, 0, 1);
    assert(!core_do(&w) && walk_of(w.player) == WALK_Z);
    put(LOCO_P + LOCO_WANT, 0x1234, 4);   /* a mission asks for another walk: Reset falls back to the game's default */
    assert(!core_do(&reset) && walk_of(w.player) == WALK_J && !load_record(&r) && !r.walk);
    put(0x2c108, 0, 4);   /* their walk can't be read */
    assert(core_do(&w) && walk_of(w.player) == WALK_J && !load_record(&r) && !r.walk);
    put(0x2c108, WALK_Z, 4);
    r = (struct recovery){.version = 2, .pid = pid, .start = game_start, .original = NOSTAGE, .edit = NOSTAGE, .walk = 77};
    assert(!save_record(&r) && !load_record(&r) && r.version == 3 && !r.walk);   /* version 2's padding is ignored */
    assert(!remove(REC_FILE) && !remove(REC_DIR "/lock") && !rmdir(REC_DIR));
    assert(!fclose(log) && !remove("test.log"));
    assert(!chdir("../..") && !rmdir(dir));
    puts("Ownership, recovery, look, height, walk, shutdown and 50 copy/reset checks passed");
}
