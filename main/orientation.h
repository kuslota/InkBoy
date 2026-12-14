#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "gb_emulator.h"

/* Fixed once at boot, before anything draws; a mode change restarts the device. */
void orientation_set(bool rotated);
bool orientation_rotated(void);
/* 180 degree turn of a 160x144 packed frame in one pass, so the panel path needs no rotation. */
void orientation_rotate_packed(uint8_t *dst, const uint8_t *src);
