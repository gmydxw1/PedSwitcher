// PedSwitcher (was Characters): become any ped, or wear their look, from the phone (pedswap as a FruitBasket app; logic in core.c).
// A button only queues the action: a worker thread runs it, since each game call waits for the phone's script tick.
// Pages (layout.py): 0 Home, 1 Become any ped, 2 Change my look, 3 the A-Z ped list (from 1), 5 the same list plus
// someone nearby (from 2: Copy from). The pages share one screen and its six texts, so render() writes the texts of the
// page on screen (the lists reuse 0, 1 and 3; page 5 also 5 for the nearby row).
// The list holds only the ROWS names shown: paging rewrites one text (no per-ped state, nothing grows).
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <time.h>
#include "phone.h"
#include "app_gen.h"
#include "core.h"

#define ROWS 8                         /* layout.py ROWS */
#define LA "\xe2\x80\xb9 "             /* ‹ */
#define RA " \xe2\x80\xba"             /* › */
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static int g_pending = -1, g_arg, g_busy, g_standin = CH_JASON, g_refresh = 1;
static int g_pick, g_src, g_near_mode;  /* the picked ped (list), the nearby one, which of the two looks copy from */
static int g_page, g_top, g_row;
static int g_guard = 1; static double g_guard_ask, g_now;   /* the autosave guard (default on); Off needs a second press */
static char g_check[160] = " ";       /* the page on screen; the list's first row and the focused row */
/* the worker only fills these (under g_mu); app_tick sends them: the client is not thread-safe */
static char g_playing[64] = "-", g_me[32] = "self", g_note[256] = " ";
static char g_near[16][48];
static int g_nnear, g_dirty = 1;

static void set_note(const char *s) { pthread_mutex_lock(&g_mu); snprintf(g_note, sizeof g_note, "%s", s); g_dirty = 1; pthread_mutex_unlock(&g_mu); }
static void dirty(void) { pthread_mutex_lock(&g_mu); g_dirty = 1; pthread_mutex_unlock(&g_mu); }
static void kick(void) { pthread_mutex_lock(&g_mu); g_refresh = 1; pthread_cond_signal(&g_cv); pthread_mutex_unlock(&g_mu); }
static void show(void) {
    char b[64], lab[16][48];
    int st, c = core_who(&st);
    core_player_name(b, sizeof b);
    int n = core_near(lab, 16);
    pthread_mutex_lock(&g_mu);
    snprintf(g_playing, sizeof g_playing, "%s", b);
    if (c != CH_NONE) snprintf(g_me, sizeof g_me, "%s", core_name(c == CH_ZACH ? st : c));
    memcpy(g_near, lab, sizeof lab); g_nnear = n;
    core_guard_status(g_check, sizeof g_check);
    if (g_src >= n) g_src = n ? n - 1 : 0;
    g_dirty = 1;
    pthread_mutex_unlock(&g_mu);
}
static void save_str(const char *nm, const char *v) {
    char p[256]; snprintf(p, sizeof p, "%s/%s", phone_dir(), nm);
    FILE *f = fopen(p, "w"); if (f) { fprintf(f, "%s\n", v); fclose(f); }
}
static void *worker(void *u) {
    (void)u;
    for (;;) {
        pthread_mutex_lock(&g_mu);
        while (g_pending < 0 && !g_refresh) {   /* wakes every second for the guard heartbeat (this thread only) */
            struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_sec += 1;
            if (pthread_cond_timedwait(&g_cv, &g_mu, &ts)) { pthread_mutex_unlock(&g_mu); core_guard_beat(); pthread_mutex_lock(&g_mu); }
        }
        int a = g_pending, arg = g_arg, st = g_standin; g_pending = -1; g_refresh = 0; g_busy = a >= 0;
        pthread_mutex_unlock(&g_mu);
        if (a >= 0) { set_note("Working - keep the phone open..."); core_do(a, st, arg); set_note(core_msg()); }
        else if (core_guard_service() > 0) set_note(core_msg());
        else if (core_hold() > 0) set_note(core_msg());
        else if (g_guard && core_guard_probe() > 0) {}
        show();
        g_busy = 0;
    }
    return NULL;
}

/* ---- the list ---- */
static int is_list(int p) { return p == 3 || p == 5; }
static int letter_of(int i) { int c = toupper((unsigned char)core_ped_name(i)[0]); return c >= 'A' && c <= 'Z' ? c : '#'; }
static void list_clamp(void) { int n = core_npeds(); if (g_top > n - ROWS) g_top = n - ROWS; if (g_top < 0) g_top = 0; }
static void render_list(void) {
    char t[512]; int o = 0, n = core_npeds();
    for (int i = 0; i < ROWS && g_top + i < n && o < (int)sizeof t - 64; i++)
        o += snprintf(t + o, sizeof t - o, "%s%s%s", i ? "~n~ ~n~" : "", g_top + i == g_pick && !(g_page == 5 && g_near_mode) ? "\xe2\x9c\x93 " : "", core_ped_name(g_top + i));
    phone_text(0, o ? t : " ");
    char l[32]; snprintf(l, sizeof l, LA "%c" RA, letter_of(g_top)); phone_text(1, l);
    char r[128]; snprintf(r, sizeof r, "%d-%d of %d.  Left / Right: more (hold: faster).  Cross: pick.", g_top + 1, g_top + ROWS < n ? g_top + ROWS : n, n);
    phone_text(3, r);
    if (g_page == 5) {   /* someone nearby (a check mark: the looks copy from them) */
        char v[96]; snprintf(v, sizeof v, "%s" LA "%s" RA, g_near_mode && g_nnear ? "\xe2\x9c\x93 " : "", g_nnear ? g_near[g_src] : "nobody nearby");
        phone_text(5, v);
    }
}
/* the texts of the page on screen (from the tick, under g_mu); the pages share the six texts */
static void render(void) {
    char v[96];
    phone_int(0, is_list(g_page));
    switch (g_page) {
    case 3: case 5: render_list(); return;
    case 0:
        snprintf(v, sizeof v, "Playing as %s", g_playing); phone_text(0, v);
        snprintf(v, sizeof v, "Reset to plain %s", g_me); phone_text(3, v);
        break;
    case 1:
        phone_text(1, core_name(g_standin)); phone_text(4, core_ped_name(g_pick));
        break;
    case 4:
        phone_text(0, g_guard ? "On" : "Off (risky)");
        phone_text(1, g_guard ? g_check : "The guard is off: autosaves are not held while you play as a stand-in.");
        break;
    case 2:   /* Copy from: the ped picked on the list, or the one nearby */
        if (g_near_mode) snprintf(v, sizeof v, "%s (nearby)", g_nnear ? g_near[g_src] : "nobody");
        else snprintf(v, sizeof v, "%s", core_ped_name(g_pick));
        phone_text(3, v);
        break;
    }
    phone_text(2, g_note);
}

void app_init(void) {
    char p[256], nm[128];
    snprintf(p, sizeof p, "%s/standin", phone_dir());
    FILE *f = fopen(p, "r"); if (f) { int v; if (fscanf(f, "%d", &v) == 1 && (v == CH_LUCIA || v == CH_JASON)) g_standin = v; fclose(f); }
    g_pick = core_ped_find("Zach");
    snprintf(p, sizeof p, "%s/pick", phone_dir());
    f = fopen(p, "r"); if (f) { if (fgets(nm, sizeof nm, f)) { nm[strcspn(nm, "\n")] = 0; g_pick = core_ped_find(nm); } fclose(f); }
    snprintf(p, sizeof p, "%s/srcmode", phone_dir());
    f = fopen(p, "r"); if (f) { int v; if (fscanf(f, "%d", &v) == 1) g_near_mode = v == 1; fclose(f); }
    snprintf(p, sizeof p, "%s/guard", phone_dir());
    f = fopen(p, "r"); if (f) { int v; if (fscanf(f, "%d", &v) == 1) g_guard = v != 0; fclose(f); }
    core_guard_enable(g_guard);
    snprintf(p, sizeof p, "%s/pedswap.log", phone_dir());
    core_init(fopen(p, "a"));
    pthread_t t; pthread_create(&t, NULL, worker, NULL);
}
void app_tick(double now) {
    static double last;
    g_now = now;
    pthread_mutex_lock(&g_mu);
    if (g_dirty) { render(); g_dirty = 0; }
    pthread_mutex_unlock(&g_mu);
    if (now - last > 3 && !g_busy) { last = now; kick(); }
    { static double fb; if (now - fb > 3) { fb = now; phone_require(0, core_fb_ok()); } }   /* layout.py requires[0] */
}
/* held Left / Right speed up: 1, then 5, then 25 steps a press */
static int accel(void) { int r = phone_repeat(); return r < 3 ? 1 : r < 10 ? 5 : 25; }
static void set_mode(int near) { g_near_mode = near; save_str("srcmode", near ? "1" : "0"); }
void app_event(int ev) {
    if (ev == PHONE_EV_GAME) { kick(); return; }   /* the game closed or a new one started: the worker finds it and starts over for it */
    int a = -1, arg = 0, left = (ev & PHONE_EV_LEFT) != 0, base = ev & ~PHONE_EV_LEFT;
    if (ev >= PHONE_EV_PAGE(0) && ev <= PHONE_EV_PAGE(7)) {
        g_page = ev - PHONE_EV_PAGE(0);
        if (is_list(g_page)) { g_top = g_pick - g_pick % ROWS; list_clamp(); }   /* open on the picked ped's rows */
        dirty();
        if (g_page == 2 || g_page == 5) kick();   /* fresh nearby names */
        return;
    }
    static const int rows[ROWS] = {EV_PEDSWAP_ROW0, EV_PEDSWAP_ROW1, EV_PEDSWAP_ROW2, EV_PEDSWAP_ROW3,
                                   EV_PEDSWAP_ROW4, EV_PEDSWAP_ROW5, EV_PEDSWAP_ROW6, EV_PEDSWAP_ROW7};
    for (int i = 0; i < ROWS; i++) if (ev == rows[i]) { g_row = i; return; }
    if (base == EV_PEDSWAP_SCROLL) {   /* Left / Right on a row: the previous / next ROWS (held: faster) */
        if (!is_list(g_page)) return;
        g_top += (left ? -1 : 1) * ROWS * accel(); list_clamp(); dirty();
        return;
    }
    if (base == EV_PEDSWAP_LETTER) {   /* the first ped of the previous / next letter (wrapping) */
        int n = core_npeds(), i = g_top, cur = letter_of(g_top);
        if (left) {
            while (i > 0 && letter_of(i - 1) == cur) i--;          /* the start of this letter */
            if (i == g_top || g_top == n - ROWS) {                 /* already there: the letter before */
                i = i > 0 ? i - 1 : n - 1; int l = letter_of(i);
                while (i > 0 && letter_of(i - 1) == l) i--;
            }
        } else { while (i < n && letter_of(i) == cur) i++; if (i >= n) i = 0; }
        g_top = i; list_clamp(); dirty();
        return;
    }
    if (ev == EV_PEDSWAP_CHOOSE) {
        int i = g_top + g_row;
        if (i >= core_npeds()) return;
        g_pick = i; save_str("pick", core_ped_name(g_pick)); set_mode(0);
        char m[96]; snprintf(m, sizeof m, "Picked %s", core_ped_name(g_pick)); set_note(m);
        return;
    }
    if (base == EV_PEDSWAP_GUARD) {
        if (!g_guard) { g_guard = 1; core_guard_enable(1); kick(); save_str("guard", "1"); set_note("Autosave guard on"); return; }
        if (g_now - g_guard_ask > 10) {
            g_guard_ask = g_now;
            set_note("Warning: with the guard off, an autosave while you're a stand-in can save the swap into your game and break "
                     "that save. Press again within 10 s to turn it off.");
            return;
        }
        g_guard = 0; g_guard_ask = 0; core_guard_enable(0); kick(); save_str("guard", "0"); set_note("Autosave guard OFF - keep manual saves, and switch back before saving");
        return;
    }
    if (base == EV_PEDSWAP_STANDIN) {
        char v[8];
        g_standin = g_standin == CH_JASON ? CH_LUCIA : CH_JASON; snprintf(v, sizeof v, "%d", g_standin); save_str("standin", v);
        dirty();
        return;
    }
    if (base == EV_PEDSWAP_WHO) {   /* someone nearby: Left / Right step (Right and Cross are one event); copy from them */
        pthread_mutex_lock(&g_mu);
        if (g_nnear && (left || g_near_mode)) g_src = ((g_src + (left ? -1 : 1)) % g_nnear + g_nnear) % g_nnear;
        g_dirty = 1;
        pthread_mutex_unlock(&g_mu);
        set_mode(1);
        return;
    }
    int part = -1;
    if (ev == EV_PEDSWAP_BECOME) { a = CORE_BECOME; arg = g_pick; }
    if (ev == EV_PEDSWAP_RESET) a = CORE_RESET;
    if (ev == EV_PEDSWAP_CLEANUP) a = CORE_CLEANUP;
    if (ev == EV_PEDSWAP_DEFAULT) a = CORE_DEFAULT;
    if (ev == EV_PEDSWAP_CLOTHES) part = PART_CLOTHES;
    if (ev == EV_PEDSWAP_BODY) part = PART_BODY;
    if (ev == EV_PEDSWAP_BODYCLOTHES) part = PART_NONHEAD;
    if (ev == EV_PEDSWAP_HEAD) part = PART_HEAD;
    if (ev == EV_PEDSWAP_WHOLE) part = PART_WHOLE;
    if (ev == EV_PEDSWAP_WALK) part = PART_WALK;
    if (ev == EV_PEDSWAP_HEIGHT) part = PART_HEIGHT;
    if (part >= 0) {
        if (g_near_mode && !g_nnear) { set_note("Nobody nearby to copy from: walk up to someone, or pick a ped from the list"); return; }
        a = g_near_mode ? CORE_COPYNEAR : CORE_COPYPED; arg = (g_near_mode ? g_src : g_pick) | part << 16;
    }
    if (a < 0) return;
    if (g_busy) { set_note("Still working on the last one"); return; }
    pthread_mutex_lock(&g_mu); g_pending = a; g_arg = arg; pthread_cond_signal(&g_cv); pthread_mutex_unlock(&g_mu);
}
