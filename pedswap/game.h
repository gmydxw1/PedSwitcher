/* Shared by the phone worker and the standalone diagnostics. */
#ifdef PEDCORE_LIB
#include <phone.h>
static int g_native_error;
#endif

static uint64_t H_PLAYERPED, H_RESIDENT, player_ptr;
#ifdef PEDCORE_LIB
static uint64_t H_REQUEST, H_RELEASE, H_HEADING, H_DELETE_PED, H_CLAIM, H_OWNED;
static uint64_t H_LOOK_READY, H_LOOK_APPLY, H_STAGE_ALLOC, H_STAGE_CAPT, H_STAGE_RM, H_STAGE_ADD, H_STAGE_FREE, H_HEIGHT_PRESET;
#else
static uint64_t H_VALID, H_KEY;
#endif

static int resolve_game(void) {
    static const struct { uint64_t *addr; const char *name; } symbols[] = {
        {&player_ptr, "PLAYER_PED_PTR"},
        {&H_PLAYERPED, "PLAYER_PED_ID"},
        {&H_RESIDENT, "HAS_MODEL_LOADED"},
#ifndef PEDCORE_LIB
        {&H_VALID, "IS_MODEL_VALID"},
        {&H_KEY, "PLAYER_CHARACTER_KEY"},
#else
        {&H_REQUEST, "REQUEST_MODEL"},
        {&H_RELEASE, "SET_MODEL_AS_NO_LONGER_NEEDED"},
        {&H_HEADING, "GET_ENTITY_HEADING"},
        {&H_DELETE_PED, "DELETE_PED"},
        {&H_CLAIM, "SET_ENTITY_AS_MISSION_ENTITY"},
        {&H_OWNED, "DOES_ENTITY_BELONG_TO_THIS_SCRIPT"},
        {&H_LOOK_READY, "PED_LOOK_READY"},
        {&H_LOOK_APPLY, "PED_LOOK_APPLY"},
        {&H_STAGE_ALLOC, "PED_LOOK_STAGE_ALLOC"},
        {&H_STAGE_CAPT, "PED_LOOK_STAGE_CAPTURE"},
        {&H_STAGE_RM, "PED_LOOK_STAGE_REMOVE"},
        {&H_STAGE_ADD, "PED_LOOK_STAGE_ADD"},
        {&H_STAGE_FREE, "PED_LOOK_STAGE_FREE"},
        {&H_HEIGHT_PRESET, "PED_HEIGHT_PRESET"},
#endif
    };
    for (unsigned i = 0; i < sizeof symbols / sizeof *symbols; i++) {
#ifdef PEDCORE_LIB
        *symbols[i].addr = phone_sym(symbols[i].name);
#else
        *symbols[i].addr = fb_sym(pid, symbols[i].name);
#endif
        if (!*symbols[i].addr) { LOG("Missing %s\n", symbols[i].name); return 0; }
    }
    return 1;
}

/* All calls run on the phone script, including the donor ownership checks. */
static int nc(const char *name, uint64_t fn, int argc, const uint64_t *args, uint64_t ret[3]) {
#ifdef PEDCORE_LIB
    int st = phone_game_pid() == pid ? phone_native(fn, args, argc, ret, PHONE_NATIVE_WAIT(20)) : PHONE_NATIVE_NOGAME;
    if (st && !g_native_error) g_native_error = st;
#else
    int st = fb_native(fn, args, argc, ret, PH_NATIVE_WAIT(20));
#endif
    if (st) { LOG("%s: native call failed (%d)\n", name, st); return -1; }
    LOG("%s -> %016llx %016llx %016llx\n", name, (unsigned long long)ret[0], (unsigned long long)ret[1], (unsigned long long)ret[2]);
    return 0;
}
