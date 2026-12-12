#pragma once
#include <stdio.h>
#include <stdarg.h>
/* CH_ZACH: the player is a stand-in (Zach or any listed ped) for a protagonist */
enum { CH_NONE, CH_LUCIA, CH_JASON, CH_ZACH, CORE_NEXT, CORE_BECOME, CORE_COPYNEAR, CORE_COPYPED, CORE_RESET, CORE_CLEANUP, CORE_DEFAULT };
/* look parts; CORE_COPYNEAR / CORE_COPYPED take arg = index | part << 16 */
enum { PART_WHOLE, PART_CLOTHES, PART_BODY, PART_HEAD, PART_WALK, PART_HEIGHT, NPARTS, PART_NONHEAD = NPARTS /* body + clothes (old screens) */ };
int find_game(void);
void core_init(FILE *log);
int core_fb_ok(void); /* FruitBasket says where its native-call block is (0.2.3+, phoned/ctl) */
int core_who(int *standin);
void core_player_name(char *b, int n);
int core_do(int action, int standin, int arg); /* arg: ped index (CORE_BECOME), or index | part << 16 (looks) */
const char *core_name(int c);
const char *core_msg(void);
int core_npeds(void);
const char *core_ped_name(int i);
int core_ped_find(const char *name);
int core_near(char lab[][48], int max); /* refreshes the nearby list the look actions index */
int core_hold(void); /* put a held look edit back if the game changed it (1: put back) */
/* the autosave guard's groundwork: probe whether calls work with the phone closed (worker, when idle) */
int core_guard_probe(void);
void core_guard_status(char *b, int n);
/* the autosave guard: on (default) or off; the worker services a held save; the tick keeps the heartbeat fresh */
void core_guard_enable(int on);
int core_guard_service(void);
void core_guard_beat(void);
