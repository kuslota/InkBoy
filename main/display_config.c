#include "display_config.h"
#include "fast_display.h"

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

static display_config_t fit_panel(display_config_t config)
{
#ifdef INKBOY_GDEM_PLAYER
    /* The logo, FPS strip and fill view need canvas rows this panel does not have. */
    if (config.border != BORDER_BLACK_LOGO) config.border = BORDER_WHITE;
    config.show_fps = false;
#endif
    return config;
}

display_config_t display_config_get(void)
{
    return playing ? display_config_for_game() : fit_panel(current);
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
    return fit_panel(config);
}

const gray_recovery_tuning_t *display_config_profile(graphics_t graphics)
{
    return graphics == GRAPHICS_QUALITY ? gray_recovery_quality() : graphics == GRAPHICS_BALANCED ? gray_recovery_balanced() : NULL;
}

const gray_recovery_tuning_t *display_config_recovery(const display_config_t *config)
{
    if (config->mode != DISPLAY_GRAYSCALE) return NULL;
    if (config->graphics != GRAPHICS_CUSTOM) return display_config_profile(config->graphics);
    /* A card from another InkBoy can ask for Custom before this one has any. */
    return config->custom_saved ? &config->custom : gray_recovery_balanced();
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
    static const char *const names[BORDER_COUNT] = {
#ifdef INKBOY_GDEM_PLAYER
        "BLACK",
#else
        "BLACK LOGO",
#endif
        "WHITE", "WHITE LOGO", "FILL SCREEN"};
    return border < BORDER_COUNT ? names[border] : names[BORDER_WHITE];
}

const char *display_config_graphics_name(graphics_t graphics)
{
    static const char *const names[GRAPHICS_COUNT] = {"QUALITY", "BALANCED", "PERFORMANCE", "CUSTOM"};
    return graphics < GRAPHICS_COUNT ? names[graphics] : names[GRAPHICS_BALANCED];
}
