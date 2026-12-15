#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "display_mode.h"
#include "gray_recovery.h"

/* What surrounds the game image during play. */
typedef enum { BORDER_BLACK_LOGO, BORDER_WHITE, BORDER_WHITE_LOGO, BORDER_FILL, BORDER_COUNT } game_border_t;

/* How grayscale games clean up grays once the picture stops moving. */
typedef enum { GRAPHICS_QUALITY, GRAPHICS_BALANCED, GRAPHICS_PERFORMANCE, GRAPHICS_CUSTOM, GRAPHICS_COUNT } graphics_t;

typedef struct {
    display_mode_t mode;
    uint8_t dither_black_pulses, dither_white_pulses;
    bool show_fps;
    game_border_t border;
    graphics_t graphics;
    bool scene_refresh;
    bool custom_saved;
    graphics_t custom_base;
    gray_recovery_tuning_t custom;
} display_config_t;

enum { VIDEO_MODE = 1, VIDEO_BORDER = 2, VIDEO_GRAPHICS = 4, VIDEO_SCENE_REFRESH = 8 };

/* One game's choices. Only the settings flagged in `overrides` differ from the global ones. */
typedef struct {
    unsigned overrides;
    display_mode_t mode;
    game_border_t border;
    graphics_t graphics;
    bool scene_refresh;
} game_video_t;

/* Global settings, or the loaded game's while it plays. */
display_config_t display_config_get(void);
void display_config_set(const display_config_t *config);

game_video_t display_config_game_video(void);
void display_config_set_game_video(const game_video_t *video);
/* Global settings with the loaded game's overrides on top. */
display_config_t display_config_for_game(void);
void display_config_set_playing(bool playing);

/* NULL when the configuration leaves grays alone. */
const gray_recovery_tuning_t *display_config_recovery(const display_config_t *config);
const gray_recovery_tuning_t *display_config_profile(graphics_t graphics);

const char *display_config_mode_name(void);
const char *display_config_mode_label(display_mode_t mode);
const char *display_config_border_name(game_border_t border);
const char *display_config_graphics_name(graphics_t graphics);
