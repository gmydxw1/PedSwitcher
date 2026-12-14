// PedSwitcher. The worker makes all game calls, the phone thread renders and queues actions.
#include <pthread.h>
#include <time.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "phone.h"
#include "proto.h"
#include "app_gen.h"
#include "core.h"

#define ROWS 8                         /* layout.py ROWS */
#define LA "\xe2\x80\xb9 "             /* ‹ */
#define RA " \xe2\x80\xba"             /* › */
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static pthread_t g_worker;
static int g_started, g_stop, g_pending, g_busy, g_refresh = 1, g_dirty = 1;
static struct action g_current, g_job;
static int g_pick, g_src = -1, g_near_mode, g_page, g_top, g_row;
static char g_playing[64] = "-", g_note[256] = " ";
static struct nearby g_near[16];
static int g_nnear, g_matches = 1;

/* Long ped names used to run left over the row label. Break before "(F, young)" (or near the middle)
 * so the whole name stays on its own two lines in the phone UI. */
static void wrap_name(char *dst, size_t size, const char *src) {
    const char *br = strstr(src, " (");
    if (!br && strlen(src) > 24) {
        const char *mid = src + strlen(src) / 2;
        br = strchr(mid, ' ');
        if (!br) br = strrchr(src, ' ');
    }
    if (!br || br == src) { snprintf(dst, size, "%s", src); return; }
    snprintf(dst, size, "%.*s~n~%s", (int)(br - src), src, br + 1);
}
static void note_locked(const char *s) { snprintf(g_note, sizeof g_note, "%s", s); g_dirty = 1; }
static void set_note(const char *s) { pthread_mutex_lock(&g_mu); note_locked(s); pthread_mutex_unlock(&g_mu); }
static void dirty(void) { pthread_mutex_lock(&g_mu); g_dirty = 1; pthread_mutex_unlock(&g_mu); }
static void kick(void) { pthread_mutex_lock(&g_mu); g_refresh = 1; pthread_cond_signal(&g_cv); pthread_mutex_unlock(&g_mu); }
static void show(void) {
    char name[64];
    struct nearby list[16];
    struct action current = {0};
    int n = core_refresh(&current, list, 16, name, sizeof name);
    pthread_mutex_lock(&g_mu);
    if (g_src >= 0) {
        struct ped old = g_near[g_src].ped;
        g_src = -1;
        if (current.pid == g_current.pid && current.start == g_current.start)
            for (int i = 0; i < n; i++)
                if (list[i].ped.handle == old.handle && list[i].ped.ent == old.ent && list[i].ped.arch == old.arch) g_src = i;
    }
    g_matches = core_game_matches();
    g_current = current;
    snprintf(g_playing, sizeof g_playing, "%s", name);
    memcpy(g_near, list, n * sizeof *list); g_nnear = n;
    g_dirty = 1;
    pthread_mutex_unlock(&g_mu);
}
static void *worker(void *u) {
    (void)u;
    pthread_mutex_lock(&g_mu);
    for (;;) {
        while (!g_stop && !g_pending && !g_refresh) {
            struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_sec += 1;
            if (pthread_cond_timedwait(&g_cv, &g_mu, &ts) != 0 && !g_stop && !g_pending && !g_refresh) {
                pthread_mutex_unlock(&g_mu);
                core_tick(); /* save guard heartbeat + armour re-apply, phone closed too */
                pthread_mutex_lock(&g_mu);
            }
        }
        if (g_stop && !g_pending) break;
        int run = g_pending;
        struct action job = g_job;
        g_pending = g_refresh = 0;
        pthread_mutex_unlock(&g_mu);
        if (run) {
            core_do(&job);
            pthread_mutex_lock(&g_mu);
            note_locked(core_msg());
            g_busy = 0;
            pthread_mutex_unlock(&g_mu);
        }
        show();
        pthread_mutex_lock(&g_mu);
    }
    pthread_mutex_unlock(&g_mu);
    return NULL;
}

static void stop_worker(void) {
    if (g_started) {
        pthread_mutex_lock(&g_mu);
        g_stop = 1;
        pthread_cond_signal(&g_cv);
        pthread_mutex_unlock(&g_mu);
        pthread_join(g_worker, NULL);
    }
}

/* The SDK returns from main on both stop and replacement. Join before the payload exits. */
#ifdef main
#undef main
int phone_main(void);
int main(void) {
    int r = phone_main();
    stop_worker();
    return r;
}
#endif

static int is_list(int p) { return p == 2; }
static int letter_of(int i) { int c = toupper((unsigned char)core_ped_name(i)[0]); return c >= 'A' && c <= 'Z' ? c : '#'; }
static void list_clamp(void) { int n = core_npeds(); if (g_top > n - ROWS) g_top = n - ROWS; if (g_top < 0) g_top = 0; }
static void render_list(void) {
    char t[512]; int o = 0, n = core_npeds();
    for (int i = 0; i < ROWS && g_top + i < n && o < (int)sizeof t - 64; i++)
        o += snprintf(t + o, sizeof t - o, "%s%s%s", i ? "~n~ ~n~" : "", g_top + i == g_pick && !g_near_mode ? "\xe2\x9c\x93 " : "", core_ped_name(g_top + i));
    phone_text(0, o ? t : " ");
    char l[32]; snprintf(l, sizeof l, LA "%c" RA, letter_of(g_top)); phone_text(1, l);
    char r[128]; snprintf(r, sizeof r, "%d-%d of %d.  Left / Right: more (hold: faster).  Cross: pick.", g_top + 1, g_top + ROWS < n ? g_top + ROWS : n, n);
    phone_text(3, r);
    char raw[128], wrapped[160], v[192];
    snprintf(raw, sizeof raw, "%s", g_src >= 0 ? g_near[g_src].label : g_nnear ? g_near[0].label : "nobody nearby");
    wrap_name(wrapped, sizeof wrapped, raw);
    snprintf(v, sizeof v, "%s" LA "%s" RA, g_near_mode && g_src >= 0 ? "\xe2\x9c\x93 " : "", wrapped);
    phone_text(5, v);
}
static void render(void) {
    char raw[128], v[192];
    phone_int(0, is_list(g_page));
    if (is_list(g_page)) { render_list(); return; }
    if (g_page == 0) {
        snprintf(v, sizeof v, "Playing as %s", g_playing); phone_text(0, v);
    } else if (g_page == 1) {
        if (g_near_mode) snprintf(raw, sizeof raw, "%s", g_src >= 0 ? g_near[g_src].label : "Pick someone nearby");
        else snprintf(raw, sizeof raw, "%s", core_ped_name(g_pick));
        wrap_name(v, sizeof v, raw);
        phone_text(4, v);
    }
    phone_text(2, g_note);
}

void app_init(void) {
    char p[256], nm[128];
    /* Keep picks from before 0.1.6 until the player changes them. */
    phone_pref_text("pick", nm, sizeof nm, "");
    if (!nm[0]) {
        snprintf(p, sizeof p, "%s/pick", phone_dir());
        FILE *f = fopen(p, "r");
        if (f) { if (fgets(nm, sizeof nm, f)) nm[strcspn(nm, "\n")] = 0; fclose(f); }
    }
    g_pick = core_ped_find(nm[0] ? nm : "Zach");
    int mode = phone_pref_int("srcmode", -1);
    if (mode < 0) {
        snprintf(p, sizeof p, "%s/srcmode", phone_dir());
        FILE *f = fopen(p, "r");
        if (f) { if (fscanf(f, "%d", &mode) != 1) mode = 0; fclose(f); }
    }
    g_near_mode = mode == 1;
    snprintf(p, sizeof p, "%s/pedswap.log", phone_dir());
    FILE *log = fopen(p, "a");
    if (!log) { set_note("Can't open PedSwitcher's log"); return; }
    core_init(log);
    g_started = pthread_create(&g_worker, NULL, worker, NULL) == 0;
    if (!g_started) { set_note("Couldn't start PedSwitcher"); fclose(log); }
}
void app_tick(double now) {
    static double last;
    pthread_mutex_lock(&g_mu);
    phone_require(0, !!(phone_host_caps() & PH_CAP_NATIVE));
    phone_require(APP_REQ_GAME, g_matches && phone_game_supported() != 0);
    if (g_dirty) { render(); g_dirty = 0; }
    if (now - last > 3 && !g_busy) { last = now; g_refresh = 1; pthread_cond_signal(&g_cv); }
    pthread_mutex_unlock(&g_mu);
}
/* held Left / Right speed up: 1, then 5, then 25 steps a press */
static int accel(void) { int r = phone_repeat(); return r < 3 ? 1 : r < 10 ? 5 : 25; }
static void set_mode(int near) { g_near_mode = near; phone_pref_set_int("srcmode", near); }
void app_event(int ev) {
    if (ev == PHONE_EV_GAME) { kick(); return; }   /* the game closed or a new one started: the worker finds it and starts over for it */
    int left = (ev & PHONE_EV_LEFT) != 0, base = ev & ~PHONE_EV_LEFT;
    if (ev >= PHONE_EV_PAGE(0) && ev <= PHONE_EV_PAGE(7)) {
        g_page = ev - PHONE_EV_PAGE(0);
        if (is_list(g_page)) { g_top = g_pick - g_pick % ROWS; list_clamp(); }   /* open on the picked ped's rows */
        dirty();
        if (g_page == 1 || g_page == 2) kick();   /* fresh nearby names */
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
        g_pick = i; phone_pref_set_text("pick", core_ped_name(g_pick)); set_mode(0);
        char m[96]; snprintf(m, sizeof m, "Picked %s", core_ped_name(g_pick)); set_note(m);
        return;
    }
    if (base == EV_PEDSWAP_WHO) {   /* someone nearby: Left / Right step (Right and Cross are one event); copy from them */
        pthread_mutex_lock(&g_mu);
        if (g_nnear) {
            if (g_src < 0) g_src = left ? g_nnear - 1 : 0;
            else if (left || g_near_mode) g_src = (g_src + (left ? -1 : 1) + g_nnear) % g_nnear;
        }
        g_dirty = 1;
        pthread_mutex_unlock(&g_mu);
        set_mode(1);
        return;
    }
    int part = -1;
    if (ev == EV_PEDSWAP_CLOTHES) part = PART_CLOTHES;
    if (ev == EV_PEDSWAP_BODY) part = PART_BODY;
    if (ev == EV_PEDSWAP_BODYCLOTHES) part = PART_NONHEAD;
    if (ev == EV_PEDSWAP_HEAD) part = PART_HEAD;
    if (ev == EV_PEDSWAP_WHOLE) part = PART_WHOLE;
    if (ev == EV_PEDSWAP_HEIGHT) part = PART_HEIGHT;
    if (ev == EV_PEDSWAP_WALK) part = PART_WALK;
    if (part < 0 && ev != EV_PEDSWAP_RESET && ev != EV_PEDSWAP_CLEANUP) return;
    pthread_mutex_lock(&g_mu);
    if (!g_started) note_locked("PedSwitcher isn't running");
    else if (g_busy) note_locked("Still working on the last one");
    else if (part >= 0 && g_near_mode && g_src < 0) note_locked("Pick someone nearby again");
    else {
        g_job = g_current;
        g_job.kind = ev == EV_PEDSWAP_RESET ? CORE_RESET : ev == EV_PEDSWAP_CLEANUP ? CORE_CLEANUP :
                     g_near_mode ? CORE_COPYNEAR : CORE_COPYPED;
        g_job.index = g_pick; g_job.part = part;
        if (g_job.kind == CORE_COPYNEAR) {
            g_job.donor = g_near[g_src].ped;
            snprintf(g_job.donor_name, sizeof g_job.donor_name, "%s", g_near[g_src].name);
            g_job.donor_index = g_near[g_src].index;
            g_job.donor_model = g_near[g_src].model;
        } else if (g_job.kind == CORE_COPYPED) {
            snprintf(g_job.donor_name, sizeof g_job.donor_name, "%s", core_ped_name(g_pick));
            g_job.donor_index = g_pick;
            g_job.donor_model = core_ped_model(g_pick);
        }
        g_pending = g_busy = 1;
        note_locked("Working - keep the phone open...");
        pthread_cond_signal(&g_cv);
    }
    pthread_mutex_unlock(&g_mu);
}
