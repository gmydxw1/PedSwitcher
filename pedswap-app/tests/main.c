/* Host substitute for pedswap/main.c, selected only by the test include path. */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define REC_DIR "recovery"
#define LOG(...) fprintf(g, __VA_ARGS__)
#define REG 0x100
enum { H_REQUEST = 1, H_RESIDENT, H_RELEASE, H_HEADING, H_PLAYERPED, G_MKREF };
static FILE *g;
static int pid = 12, g_place[1];
static uint64_t game_start = 45, g_ctl, g_final_cave = 7, g_cave = 8;
static int find(void) { return pid; }
static uint64_t fb_ctl(void) { return 1; }
static int fb_game_pid(void) { return pid; }
static uint64_t fb_data_alloc(const char *tag, int size, int *status) { return 0x900; }
static int ensure_cave(void) { return 0; }
static int ensure_final(void) { return 0; }
static int cave_put(const char *what, uint64_t at, const uint8_t *bin, unsigned n, const uint8_t *old, unsigned m) { return 0; }
static uint64_t cave_place(const char *tag, unsigned len, uint64_t fixed) { return fixed ? fixed : 9; }
static int model_index(uint64_t id, uint32_t *idx) { *idx = 2; return 0; }
static uint64_t archetype(uint32_t idx) { return idx * 100; }
static uint32_t ped_key(uint64_t e, uint64_t *x, uint32_t *v) { return 0x072b3ff4; }
static void msleep(int n) {}
static float f32(uint64_t n) { return 0; }
static uint64_t bits(float f) { return 0; }
static int rd(uint64_t addr, void *buf, size_t len);
static int wr(uint64_t addr, const void *buf, size_t len);
static int nc(const char *name, uint64_t fn, int argc, const uint64_t *args, uint64_t ret[3]);
