#include "display_config.h"
#include "fast_display.h"

static const recovery_tuning_t quality = {.black_pulses = 4, .light_halves = 7, .dark_halves = 3, .groups = 8, .tile_edge = 8};
static const recovery_tuning_t balanced = {.black_pulses = 2, .light_halves = 5, .dark_halves = 2, .groups = 8, .tile_edge = 8};

static display_config_t current = {
    .mode = DISPLAY_GRAYSCALE,
    .dither_black_pulses = DITHER_PULSES_DEFAULT,
    .dither_white_pulses = DITHER_PULSES_DEFAULT,
    .border = BORDER_BLACK_LOGO,
    .graphics = GRAPHICS_BALANCED,
    .custom_base = GRAPHICS_BALANCED,
};
static game_video_t game_video;
static bool playing;

display_config_t display_config_get(void)
{
    return playing ? display_config_for_game() : current;
}

void display_config_set(const display_config_t *config)
{
    current = *config;
}

game_video_t display_config_game_video(void) { return game_video; }
void display_config_set_game_video(const game_video_t *video) { game_video = *video; }
void display_config_set_playing(bool value) { playing = value; }

display_config_t display_config_for_game(void)
{
    display_config_t config = current;
    if (game_video.overrides & VIDEO_MODE) config.mode = game_video.mode;
    if (game_video.overrides & VIDEO_BORDER) config.border = game_video.border;
    if (game_video.overrides & VIDEO_GRAPHICS) config.graphics = game_video.graphics;
    if (game_video.overrides & VIDEO_SCENE_REFRESH) config.scene_refresh = game_video.scene_refresh;
    return config;
}

const recovery_tuning_t *display_config_profile(graphics_t graphics)
{
    return graphics == GRAPHICS_QUALITY ? &quality : graphics == GRAPHICS_BALANCED ? &balanced : NULL;
}

const recovery_tuning_t *display_config_recovery(const display_config_t *config)
{
    if (config->mode != DISPLAY_GRAYSCALE) return NULL;
    if (config->graphics != GRAPHICS_CUSTOM) return display_config_profile(config->graphics);
    /* A card from another InkBoy can ask for Custom before this one has any. */
    return config->custom_saved ? &config->custom : &balanced;
}

const char *display_config_mode_label(display_mode_t mode)
{
    return mode == DISPLAY_STANDARD ? "STANDARD WAVESHARE" : mode == DISPLAY_DITHERED ? "FAST DITHERED" : "FAST GRAYSCALE";
}

const char *display_config_mode_name(void)
{
    return display_config_mode_label(current.mode);
}

const char *display_config_border_name(game_border_t border)
{
    static const char *const names[BORDER_COUNT] = {"BLACK LOGO", "WHITE", "WHITE LOGO", "FILL SCREEN"};
    return border < BORDER_COUNT ? names[border] : names[BORDER_WHITE];
}

const char *display_config_graphics_name(graphics_t graphics)
{
    static const char *const names[GRAPHICS_COUNT] = {"QUALITY", "BALANCED", "PERFORMANCE", "CUSTOM"};
    return graphics < GRAPHICS_COUNT ? names[graphics] : names[GRAPHICS_BALANCED];
}
