#!/usr/bin/env python3
"""Play real sessions with each graphics profile and follow the pulses of one recovered area."""
from host_build import run, DISPLAY_MODULES, SESSION_FAKES, GB_VIDEO

CODE = r'''
#include "gray_recovery.h"
static gray_recovery_t *watch_create(const uint8_t *packed, const gray_recovery_tuning_t *tuning, bool scene_refresh);
static bool watch_frame(gray_recovery_t *recovery, uint8_t *packed);
#define gray_recovery_create watch_create
#define gray_recovery_frame watch_frame
#include "game_session.c"
#undef gray_recovery_create
#undef gray_recovery_frame
#include <assert.h>
#include "fake_gb_emulator.h"
#include "fake_input.h"
#include "fake_menu.h"
#include "host_fakes.h"
#include "host_panel.h"

enum { STILL = 3000000, END = 5000000 };
static int64_t origin;
static unsigned launches, reloads;
static gray_recovery_tuning_t used;
void gray_settings_ui_load(void) { ++reloads; }
static gray_recovery_t *watch_create(const uint8_t *packed, const gray_recovery_tuning_t *tuning, bool scene_refresh)
{
    used = *tuning;
    return gray_recovery_create(packed, tuning, scene_refresh);
}
static bool watch_frame(gray_recovery_t *r, uint8_t *packed)
{
    const bool launched = gray_recovery_frame(r, packed);
    launches += launched;
    return launched;
}

/* A one-second pan between the two grays, then a still picture with one moving sprite. */
static unsigned boot_event(void)
{
    const int64_t t = host_clock_us - origin;
    const unsigned step = t < 1000000 ? (unsigned)(t / 40000) : 25;
    for (unsigned y = 0; y < 144; ++y)
        for (unsigned b = 0; b < 40; ++b)
            fake_gb.pixels[y * 40 + b] = ((b + step) / 4 + y / 16) & 1 ? 0x55 : 0xaa;
    if (t < STILL)
        for (unsigned y = 64; y < 80; ++y)
            for (unsigned b = 16; b < 20; ++b) fake_gb.pixels[y * 40 + b] = (t / 40000) & 1 ? 0xff : 0;
    latest_frame_publish(&completed_frame, fake_gb.pixels);
    return t >= END ? INPUT_SELECT : 0;
}

static void on_full(const uint8_t *frame) { (void)frame; if (host_panel.fulls == 1) origin = host_clock_us; }
static bool no_recovery_memory(size_t size, unsigned caps) { (void)caps; return size > 130000; }

static void play(display_config_t global, game_video_t game, bool fail_memory)
{
    assert(screen_close());
    host_fakes_reset(); host_panel_reset(); fake_gb_reset();
    host_panel.scan_us = 14000; host_panel.resume_us = 120000; host_panel.full_us = 10000;
    host_panel.on_full = on_full;
    fake_input_boot_event = boot_event;
    assert(display_preset_load_active() == ESP_OK);
    display_config_set(&global);
    display_config_set_game_video(&game);
    core_lock = xSemaphoreCreateMutex();
    atomic_store(&paused, true);
    save_size = 0;
    launches = reloads = 0; used = (gray_recovery_tuning_t){0}; origin = 0;
    host_heap_fail_hook = fail_memory ? no_recovery_memory : NULL;
    assert(game_session_play() == 1 && !screen_failed() && !recovery);
    host_heap_fail_hook = NULL;
    assert(display_config_get().mode == global.mode && display_config_get().graphics == global.graphics);
    const unsigned fulls = host_panel.fulls;
    assert(fulls == 1);
    screen_draw_menu(screen_panel(), "HOME", "", (const char *const[]){"RESUME GAME"}, 1, 0);
    const bool mode_changes = game.overrides & VIDEO_MODE && game.mode != global.mode;
    assert(screen_present(true) && host_panel.fulls == fulls + mode_changes);
    while (screen_pending()) assert(screen_service() >= 0);
}

int main(void)
{
    const display_config_t balanced = {.mode = DISPLAY_GRAYSCALE, .dither_black_pulses = 8, .dither_white_pulses = 8, .graphics = GRAPHICS_BALANCED};
    play(balanced, (game_video_t){0}, false);
    const unsigned gradual = launches;
    assert(gradual >= 8 && reloads == 1 && gray_recovery_tuning_equal(&used, gray_recovery_balanced()));

    play(balanced, (game_video_t){.overrides = VIDEO_GRAPHICS | VIDEO_SCENE_REFRESH, .graphics = GRAPHICS_QUALITY, .scene_refresh = true}, false);
    assert(launches && launches < gradual && gray_recovery_tuning_equal(&used, gray_recovery_quality()));

    play(balanced, (game_video_t){.overrides = VIDEO_GRAPHICS, .graphics = GRAPHICS_PERFORMANCE}, false);
    assert(!launches && !used.black_pulses && !reloads);

    play(balanced, (game_video_t){.overrides = VIDEO_MODE, .mode = DISPLAY_DITHERED}, false);
    assert(!launches && !used.black_pulses);

    display_config_t dithered = balanced;
    dithered.mode = DISPLAY_DITHERED;
    play(dithered, (game_video_t){0}, false);
    assert(!launches);
    play(dithered, (game_video_t){.overrides = VIDEO_MODE, .mode = DISPLAY_GRAYSCALE}, false);
    assert(launches >= 8);

    play(balanced, (game_video_t){0}, true);
    assert(!launches && !reloads);
    assert(screen_close());
    return 0;
}
'''

run(CODE, modules=DISPLAY_MODULES, fakes=SESSION_FAKES, extra_sources=[GB_VIDEO], optimize='-O2')
print('PASS: profiles and per-game overrides reach recovery; no recovery in Performance, dithered or without memory; one clean refresh when the mode changes')
