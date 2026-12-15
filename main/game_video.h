#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "display_config.h"
#include "esp_err.h"
#include "game_catalog.h"

#define GAME_VIDEO_JSON_MAX 512u

/* Writes only the overridden settings; false when `size` is too small. */
bool game_video_encode(const game_video_t *video, char *json, size_t size, size_t *length);
bool game_video_decode(const char *json, size_t length, game_video_t *video);

/* A missing file means no overrides. An unreadable one is an error and also yields none. */
esp_err_t game_video_load(const game_entry_t *game, game_video_t *video);
/* Without overrides the file is removed. */
esp_err_t game_video_save(const game_entry_t *game, const game_video_t *video);
