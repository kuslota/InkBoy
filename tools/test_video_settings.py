#!/usr/bin/env python3
"""Drive the global and per-game video menus against real storage files."""
from host_build import CJSON, PRESET_STORE_MODULES, ROM_FILE, SAVE_FILE, run

CODE = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "display_preset.h"
#include "fake_game_storage.h"
#include "fake_menu.h"
#include "game_session.h"
#include "game_video.h"
#include "gray_settings_ui.h"
#include "host_fakes.h"
#include "settings_ui.h"
#include "video_ui.h"

void gray_settings_ui_open(void) {}
void gray_settings_ui_transition_test(void) {}
esp_err_t gray_settings_ui_activate(const display_preset_t *p, bool modified) { return display_preset_set_active(p, modified); }

static const game_entry_t zelda = {"zelda.gb"}, mario = {"mario.gb"};
static const game_entry_t *game = &zelda;
const char *game_session_name(void) { return game->name; }
esp_err_t game_session_set_video(const game_video_t *video)
{
    esp_err_t error = game_video_save(game, video);
    if (!error) display_config_set_game_video(video);
    return error;
}

typedef struct { const char *title, *items; int choice; } event_t;
static event_t events[64];
static unsigned event_count, event_index;

static int scripted_menu(const char *title, const char *subtitle, const char *const *items, unsigned count,
                         unsigned *selected, int *direction)
{
    (void)subtitle; (void)selected; (void)direction;
    char joined[512] = "";
    for (unsigned i = 0; i < count; ++i) {
        assert(strlen(items[i]) <= 30); /* One line at the small menu size. */
        strcat(joined, i ? "," : ""); strcat(joined, items[i]);
    }
    assert(event_index < event_count);
    event_t e = events[event_index++];
    if (strcmp(title, e.title) || (e.items && strcmp(joined, e.items))) {
        fprintf(stderr, "event %u: got '%s' / '%s'\n   expected '%s' / '%s'\n", event_index, title, joined, e.title, e.items ? e.items : "*");
        assert(0);
    }
    return e.choice;
}

static void push(const char *title, int choice, const char *items) { events[event_count++] = (event_t){title, items, choice}; }
static void play_script(void (*open)(void))
{
    open();
    assert(event_index == event_count);
    event_index = event_count = 0;
}

static void load(const game_entry_t *next)
{
    game_video_t video;
    game = next;
    (void)game_video_load(game, &video);
    display_config_set_game_video(&video);
}

static nvs_handle_t settings;
static void restart(void)
{
    display_config_set(&(display_config_t){.mode = DISPLAY_GRAYSCALE, .graphics = GRAPHICS_BALANCED, .custom_base = GRAPHICS_BALANCED});
    settings_ui_load_display();
    settings_ui_load_toggles();
}

static const char *const BASE = "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: BALANCED,SCENE REFRESH: OFF,ADVANCED";

static void profiles(void)
{
    const gray_recovery_tuning_t *q = display_config_profile(GRAPHICS_QUALITY), *b = display_config_profile(GRAPHICS_BALANCED);
    assert(q->black_pulses == 4 && q->light_halves == 7 && q->dark_halves == 3 && q->groups == 8 && q->tile_edge == 8 && !q->keep_paths);
    assert(b->black_pulses == 2 && b->light_halves == 5 && b->dark_halves == 2 && b->groups == 8 && b->tile_edge == 8 && !b->keep_paths);
    assert(gray_recovery_tuning_valid(q) && gray_recovery_tuning_valid(b) && !display_config_profile(GRAPHICS_PERFORMANCE));
    display_config_t c = display_config_get();
    c.graphics = GRAPHICS_CUSTOM;
    assert(display_config_recovery(&c) == b);
    c.mode = DISPLAY_DITHERED;
    assert(!display_config_recovery(&c));
}

static void global_menu(void)
{
    push("DISPLAY", 2, BASE);
    push("GRAPHICS", 2, "QUALITY,BALANCED,PERFORMANCE");
    push("DISPLAY", 3, "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: PERFORMANCE,ADVANCED");
    push("ADVANCED DISPLAY", -1, "PANEL PRESET: Default,PANEL TUNING,TRANSITION TEST");
    push("DISPLAY", 0, NULL);
    push("DISPLAY MODE", 0, "FAST DITHERED,FAST GRAYSCALE,STANDARD WAVESHARE");
    push("DISPLAY", 2, "MODE: FAST DITHERED,BORDER: BLACK LOGO,ADVANCED");
    push("ADVANCED DISPLAY", -1, "PANEL PRESET: Default,PANEL TUNING");
    push("DISPLAY", 0, NULL);
    push("DISPLAY MODE", 2, NULL);
    push("DISPLAY", 0, "MODE: STANDARD WAVESHARE,BORDER: BLACK LOGO");
    push("DISPLAY MODE", 1, NULL);
    push("DISPLAY", 2, NULL);
    push("GRAPHICS", 0, NULL);
    push("DISPLAY", 3, "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: QUALITY,SCENE REFRESH: OFF,ADVANCED");
    push("DISPLAY", -1, "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: QUALITY,SCENE REFRESH: ON,ADVANCED");
    play_script(video_ui_open);
    restart();
    assert(display_config_get().graphics == GRAPHICS_QUALITY && display_config_get().scene_refresh);
}

static void custom_tuning(void)
{
    push("DISPLAY", 4, BASE);
    push("ADVANCED DISPLAY", 3, "PANEL PRESET: Default,PANEL TUNING,TRANSITION TEST,RECOVERY TUNING");
    push("RECOVERY TUNING", 1, "BLACK PULSES: 2,LIGHT RETURN: 2.5,DARK RETURN: 1,GROUPS: 8,TILE SIZE: 8,PATH MEMORY: 1 SEC");
    push("LIGHT RETURN", 1, "2,2.5,3,3.5,4"); /* The same value keeps the built-in profile. */
    push("RECOVERY TUNING", 1, NULL);
    push("LIGHT RETURN", 2, NULL);
    push("RECOVERY TUNING", 5, "BLACK PULSES: 2,LIGHT RETURN: 3,DARK RETURN: 1,GROUPS: 8,TILE SIZE: 8,PATH MEMORY: 1 SEC,RESET TO BALANCED");
    push("PATH MEMORY", 1, "1 SEC,UNTIL STILL");
    push("RECOVERY TUNING", 3, NULL);
    push("GROUPS", 3, "2,4,8,16");
    push("RECOVERY TUNING", -1, "BLACK PULSES: 2,LIGHT RETURN: 3,DARK RETURN: 1,GROUPS: 16,TILE SIZE: 8,PATH MEMORY: UNTIL STILL,RESET TO BALANCED");
    push("ADVANCED DISPLAY", -1, NULL);
    push("DISPLAY", -1, "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: CUSTOM,SCENE REFRESH: OFF,ADVANCED");
    play_script(video_ui_open);
    restart();
    display_config_t c = display_config_get();
    const gray_recovery_tuning_t saved = {.black_pulses = 2, .light_halves = 6, .dark_halves = 2, .groups = 16, .tile_edge = 8, .keep_paths = true};
    assert(c.graphics == GRAPHICS_CUSTOM && c.custom_base == GRAPHICS_BALANCED && gray_recovery_tuning_equal(display_config_recovery(&c), &saved));

    /* Resetting leaves Custom available; replacing it needs a yes. */
    push("DISPLAY", 4, NULL);
    push("ADVANCED DISPLAY", 3, NULL);
    push("RECOVERY TUNING", 6, NULL);
    push("RECOVERY TUNING", 0, "BLACK PULSES: 2,LIGHT RETURN: 2.5,DARK RETURN: 1,GROUPS: 8,TILE SIZE: 8,PATH MEMORY: 1 SEC");
    push("BLACK PULSES", 2, "1,2,4");
    push("CUSTOM GRAPHICS", 0, "CANCEL,REPLACE");
    push("RECOVERY TUNING", -1, NULL);
    push("ADVANCED DISPLAY", -1, NULL);
    push("DISPLAY", 2, BASE);
    push("GRAPHICS", 0, "QUALITY,BALANCED,PERFORMANCE,CUSTOM");
    push("DISPLAY", 4, NULL);
    push("ADVANCED DISPLAY", 3, NULL);
    push("RECOVERY TUNING", 2, "BLACK PULSES: 4,LIGHT RETURN: 3.5,DARK RETURN: 1.5,GROUPS: 8,TILE SIZE: 8,PATH MEMORY: 1 SEC");
    push("DARK RETURN", 2, "1,1.5,2");
    push("CUSTOM GRAPHICS", 1, NULL);
    push("RECOVERY TUNING", -1, "BLACK PULSES: 4,LIGHT RETURN: 3.5,DARK RETURN: 2,GROUPS: 8,TILE SIZE: 8,PATH MEMORY: 1 SEC,RESET TO QUALITY");
    push("ADVANCED DISPLAY", -1, NULL);
    push("DISPLAY", -1, NULL);
    play_script(video_ui_open);
    restart();
    c = display_config_get();
    assert(c.graphics == GRAPHICS_CUSTOM && c.custom_base == GRAPHICS_QUALITY && c.custom.dark_halves == 4 && c.custom.black_pulses == 4);

    const uint8_t broken[8] = {1, 1, 3, 5, 2, 8, 8, 0}; /* Three black pulses are not offered. */
    host_nvs_seed("gamepad", "recovery", HOST_NVS_BLOB, broken, sizeof broken);
    restart();
    assert(!display_config_get().custom_saved && display_config_get().graphics == GRAPHICS_BALANCED);
}

static void per_game(void)
{
    load(&zelda);
    push("VIDEO SETTINGS", 2, "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: BALANCED,SCENE REFRESH: OFF");
    push("GRAPHICS", 1, "GLOBAL: BALANCED,QUALITY,BALANCED,PERFORMANCE");
    push("VIDEO SETTINGS", 3, "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: QUALITY *,SCENE REFRESH: OFF,USE GLOBAL SETTINGS");
    push("SCENE REFRESH", 2, "GLOBAL: OFF,OFF,ON");
    push("VIDEO SETTINGS", -1, "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: QUALITY *,SCENE REFRESH: ON *,USE GLOBAL SETTINGS");
    play_script(video_ui_open_game);
    load(&mario);
    assert(!display_config_game_video().overrides && display_config_for_game().graphics == GRAPHICS_BALANCED);
    push("VIDEO SETTINGS", 0, NULL);
    push("DISPLAY MODE", 1, "GLOBAL: FAST GRAYSCALE,FAST DITHERED,FAST GRAYSCALE,STANDARD WAVESHARE");
    push("VIDEO SETTINGS", -1, "MODE: FAST DITHERED *,BORDER: BLACK LOGO,USE GLOBAL SETTINGS");
    play_script(video_ui_open_game);

    /* A global change reaches every setting a game has not chosen itself. */
    push("DISPLAY", 1, BASE);
    push("GAME BORDER", 3, NULL);
    push("DISPLAY", 2, NULL);
    push("GRAPHICS", 2, NULL);
    push("DISPLAY", -1, NULL);
    play_script(video_ui_open);
    load(&zelda);
    display_config_t c = display_config_for_game();
    assert(c.mode == DISPLAY_GRAYSCALE && c.border == BORDER_FILL && c.graphics == GRAPHICS_QUALITY && c.scene_refresh);
    assert(display_config_get().graphics == GRAPHICS_PERFORMANCE);
    display_config_set_playing(true);
    assert(display_config_get().graphics == GRAPHICS_QUALITY);
    display_config_set_playing(false);
    assert(display_config_get().graphics == GRAPHICS_PERFORMANCE);

    push("VIDEO SETTINGS", 2, "MODE: FAST GRAYSCALE,BORDER: FILL SCREEN,GRAPHICS: QUALITY *,SCENE REFRESH: ON *,USE GLOBAL SETTINGS");
    push("GRAPHICS", 0, "GLOBAL: PERFORMANCE,QUALITY,BALANCED,PERFORMANCE");
    push("VIDEO SETTINGS", 3, "MODE: FAST GRAYSCALE,BORDER: FILL SCREEN,GRAPHICS: PERFORMANCE,USE GLOBAL SETTINGS");
    push("VIDEO SETTINGS", -1, "MODE: FAST GRAYSCALE,BORDER: FILL SCREEN,GRAPHICS: PERFORMANCE");
    play_script(video_ui_open_game);
    assert(access("./zelda.gb.video", F_OK) != 0 && access("./mario.gb.video", F_OK) == 0);
    load(&mario);
    assert(display_config_for_game().mode == DISPLAY_DITHERED);
}

static void put(const char *text)
{
    FILE *f = fopen("./zelda.gb.video", "w");
    assert(f && fputs(text, f) >= 0);
    fclose(f);
}

static void files(void)
{
    game_video_t v, r;
    for (unsigned mask = 1; mask < 16; ++mask)
        for (unsigned n = 0; n < 4; ++n) {
            v = (game_video_t){mask, (display_mode_t)(n % DISPLAY_MODE_COUNT), (game_border_t)n, (graphics_t)n, n & 1};
            char json[GAME_VIDEO_JSON_MAX];
            size_t length;
            assert(game_video_encode(&v, json, sizeof json, &length) && game_video_decode(json, length, &r) && r.overrides == mask);
            assert(!game_video_encode(&v, json, length, &length));
            assert(!(mask & VIDEO_MODE) || r.mode == v.mode);
            assert(!(mask & VIDEO_BORDER) || r.border == v.border);
            assert(!(mask & VIDEO_GRAPHICS) || r.graphics == v.graphics);
            assert(!(mask & VIDEO_SCENE_REFRESH) || r.scene_refresh == v.scene_refresh);
        }
    assert(game_video_load(&zelda, &v) == ESP_OK && !v.overrides);
    static const char *const invalid[] = {"", "{ not json", "{}", "{\"format\":\"other\"}", "[1]",
        "{\"format\":\"inkboy-video-v1\",\"graphics\":\"ultra\"}", "{\"format\":\"inkboy-video-v1\",\"mode\":1}",
        "{\"format\":\"inkboy-video-v1\",\"border\":\"fill\",\"scene_refresh\":\"yes\"}"};
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        put(invalid[i]);
        assert(game_video_load(&zelda, &v) != ESP_OK && !v.overrides);
    }
    put("{\"format\":\"inkboy-video-v1\",\"graphics\":\"performance\",\"later\":3}");
    assert(game_video_load(&zelda, &v) == ESP_OK && v.overrides == VIDEO_GRAPHICS && v.graphics == GRAPHICS_PERFORMANCE);

    /* Neither a missing card nor a failed write may change what is active. */
    load(&zelda);
    fake_storage.mount_error = ESP_FAIL;
    push("VIDEO SETTINGS", 2, NULL);
    push("GRAPHICS", 1, NULL);
    push("VIDEO SETTINGS", -1, "MODE: FAST GRAYSCALE,BORDER: BLACK LOGO,GRAPHICS: PERFORMANCE *,USE GLOBAL SETTINGS");
    play_script(video_ui_open_game);
    assert(fake_menu_notices == 1);
    fake_storage.mount_error = ESP_OK;
    host_nvs_set_error = ESP_FAIL;
    push("DISPLAY", 2, BASE);
    push("GRAPHICS", 0, NULL);
    push("DISPLAY", 3, BASE);
    push("DISPLAY", 4, BASE);
    push("ADVANCED DISPLAY", 3, NULL);
    push("RECOVERY TUNING", 0, NULL);
    push("BLACK PULSES", 0, NULL);
    push("RECOVERY TUNING", -1, "BLACK PULSES: 2,LIGHT RETURN: 2.5,DARK RETURN: 1,GROUPS: 8,TILE SIZE: 8,PATH MEMORY: 1 SEC");
    push("ADVANCED DISPLAY", -1, NULL);
    push("DISPLAY", -1, BASE);
    play_script(video_ui_open);
    assert(fake_menu_notices == 4);
}

int main(int argc, char **argv)
{
    assert(argc == 2 && chdir(getenv("HOST_TEST_DIR")) == 0);
    host_fakes_reset();
    fake_storage_reset();
    snprintf(fake_storage.root, sizeof fake_storage.root, ".");
    fake_menu_hook = scripted_menu;
    assert(nvs_open("gamepad", NVS_READWRITE, &settings) == ESP_OK);
    settings_ui_init(settings);
    assert(display_preset_load_active() == ESP_OK);
    assert(display_config_get().graphics == GRAPHICS_BALANCED && !display_config_get().scene_refresh);
    restart();
    switch (argv[1][0]) {
    case 'p': profiles(); break;
    case 'g': global_menu(); break;
    case 'c': custom_tuning(); break;
    case 'o': per_game(); break;
    default: files(); break;
    }
    return 0;
}
'''

run(CODE, modules=['settings_ui.c', 'game_video.c', 'preset_ui.c', 'controller.c', 'display_config.c', *PRESET_STORE_MODULES],
    fakes=['fake_menu.c', 'fake_input.c', 'fake_screen.c', 'fake_game_audio.c', 'fake_game_storage.c', 'fake_ble_gamepad.c', 'fake_usb_gamepad.c'],
    extra_sources=[SAVE_FILE, ROM_FILE], vendor_sources=[CJSON], scenarios=[['profiles'], ['global'], ['custom'], ['overrides'], ['files']])
print('PASS: built-in profiles, hidden rows per mode, Custom editing and reset, sparse per-game overrides, invalid files and failed writes')
