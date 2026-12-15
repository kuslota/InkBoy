#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "gray_profile.h"

/* Returns count half pulses: 5 is 2.5. */
typedef struct {
    uint8_t black_pulses, light_halves, dark_halves, groups, tile_edge;
    bool keep_paths;
} recovery_tuning_t;

static inline bool recovery_tuning_valid(const recovery_tuning_t *t)
{
    return (t->black_pulses == 1 || t->black_pulses == 2 || t->black_pulses == 4) &&
           t->light_halves >= 4 && t->light_halves <= 8 && t->dark_halves >= 2 && t->dark_halves <= 4 &&
           (t->groups == 2 || t->groups == 4 || t->groups == 8 || t->groups == 16) &&
           (t->tile_edge == 8 || t->tile_edge == 16);
}

static inline bool recovery_tuning_equal(const recovery_tuning_t *a, const recovery_tuning_t *b)
{
    return a->black_pulses == b->black_pulses && a->light_halves == b->light_halves && a->dark_halves == b->dark_halves &&
           a->groups == b->groups && a->tile_edge == b->tile_edge && a->keep_paths == b->keep_paths;
}

/* Recovery counts on two black scans per slot from either gray. The saved preset may not use them. */
static inline gray_profile_t recovery_panel_profile(gray_profile_t profile)
{
    profile.immediate = true;
    profile.holds_lo &= ~(1u << 4);
    profile.holds_hi &= ~1u;
    return profile;
}
