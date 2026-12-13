#pragma once
#include <stdint.h>
#include <stdio.h>

enum { CH_NONE, CH_LUCIA, CH_JASON };
enum { CORE_COPYNEAR, CORE_COPYPED, CORE_RESET, CORE_CLEANUP };
enum { PART_WHOLE, PART_CLOTHES, PART_BODY, PART_HEAD, PART_NONHEAD, PART_HEIGHT, PART_WALK };
struct ped { uint64_t ent, arch; uint32_t handle; };
struct nearby { struct ped ped; char label[48]; };
struct action {
    int kind, part, index, pid;
    uint64_t start;
    struct ped player, donor;
};

void core_init(FILE *log);
int core_game_matches(void);
int core_refresh(struct action *current, struct nearby *list, int max, char *name, int size);
int core_do(const struct action *a);
const char *core_msg(void);
int core_npeds(void);
const char *core_ped_name(int i);
int core_ped_find(const char *name);
