#include "settings_ui.h"
#include "controller.h"
#include "display_config.h"
#include "display_preset.h"
#include "fast_display.h"
#include "game_audio.h"
#include "input.h"
#include "menu.h"
#include "power.h"
#include "screen.h"
#include "video_ui.h"
#include "esp_log.h"
#ifdef INKBOY_GDEM_PLAYER
#include "gdem_darkness.h"
#endif
#include <stdio.h>
#include <string.h>

static const char *TAG = "player";
static nvs_handle_t settings;
static bool sound_enabled = true;
/* 1..10 in 3 dB steps; 6 is the original fixed -12 dB, 10 is unity gain. */
#define VOLUME_MAX 10
#define VOLUME_DEFAULT 6
static uint8_t volume = VOLUME_DEFAULT;
static float volume_db(unsigned level) { return 3.0f * (float)level - 30.0f; }

void settings_ui_init(nvs_handle_t nvs) { settings = nvs; }
bool settings_ui_sound_enabled(void) { return sound_enabled; }

/* version, base, black pulses, light halves, dark halves, groups, tile edge, keep paths */
enum { RECOVERY_BLOB_VERSION = 1, RECOVERY_BLOB_BYTES = 8 };

static void load_recovery(display_config_t *config)
{
    uint8_t blob[RECOVERY_BLOB_BYTES];
    size_t size = sizeof blob;
    if (nvs_get_blob(settings, "recovery", blob, &size) || size != sizeof blob || blob[0] != RECOVERY_BLOB_VERSION ||
        blob[1] > GRAPHICS_BALANCED || blob[7] > 1) return;
    const gray_recovery_tuning_t tuning = {blob[2], blob[3], blob[4], blob[5], blob[6], blob[7]};
    if (!gray_recovery_tuning_valid(&tuning)) return;
    config->custom = tuning;
    config->custom_base = (graphics_t)blob[1];
    config->custom_saved = true;
}

esp_err_t settings_ui_save_recovery(const gray_recovery_tuning_t *t, graphics_t base)
{
    const uint8_t blob[RECOVERY_BLOB_BYTES] = {RECOVERY_BLOB_VERSION, (uint8_t)base, t->black_pulses, t->light_halves,
                                               t->dark_halves, t->groups, t->tile_edge, t->keep_paths};
    esp_err_t error = nvs_set_blob(settings, "recovery", blob, sizeof blob);
    return error ? error : nvs_commit(settings);
}

static void load_graphics(display_config_t *config)
{
    load_recovery(config);
    uint8_t stored;
    if (nvs_get_u8(settings, "graphics", &stored) == ESP_OK && stored < GRAPHICS_COUNT &&
        (stored != GRAPHICS_CUSTOM || config->custom_saved)) config->graphics = (graphics_t)stored;
    if (nvs_get_u8(settings, "scene_refresh", &stored) == ESP_OK && stored <= 1) config->scene_refresh = stored;
    ESP_LOGI(TAG, "PLAYER_GRAPHICS,profile,%u,scene_refresh,%u", config->graphics, config->scene_refresh);
}

void settings_ui_load_display(void)
{
    display_config_t config = display_config_get();
    uint8_t stored_mode;
    if (nvs_get_u8(settings, "display_mode", &stored_mode) == ESP_OK && stored_mode < DISPLAY_MODE_COUNT)
        config.mode = (display_mode_t)stored_mode;
    load_graphics(&config);
    const display_preset_t *dithered = display_preset_active(DISPLAY_DITHERED);
    config.dither_black_pulses = dithered->black_pulses;
    config.dither_white_pulses = dithered->white_pulses;
    display_config_set(&config);
    ESP_LOGI(TAG, "PLAYER_DITHER_SETTINGS,black,%u,white,%u", config.dither_black_pulses, config.dither_white_pulses);
    ESP_LOGI(TAG, "PLAYER_SETTINGS,mode,%u", config.mode);
}

void settings_ui_load_toggles(void)
{
    display_config_t config = display_config_get();
    uint8_t stored_fps=0;
    if (nvs_get_u8(settings,"show_fps",&stored_fps)==ESP_OK && stored_fps<=1)
        config.show_fps=stored_fps;
    display_config_set(&config);
    ESP_LOGI(TAG,"PLAYER_FPS,enabled,%u",config.show_fps);
    uint8_t stored_border;
    if (nvs_get_u8(settings, "border", &stored_border) == ESP_OK && stored_border < BORDER_COUNT)
        config.border = (game_border_t)stored_border;
    display_config_set(&config);
    ESP_LOGI(TAG, "PLAYER_BORDER,border,%u", config.border);
#ifdef INKBOY_GDEM_PLAYER
    gdem_darkness_load(settings);
#endif
    uint8_t stored_sound = 1;
    if (nvs_get_u8(settings, "sound", &stored_sound) == ESP_OK && stored_sound <= 1)
        sound_enabled = stored_sound;
    uint8_t stored_volume;
    if (nvs_get_u8(settings, "volume", &stored_volume) == ESP_OK && stored_volume >= 1 && stored_volume <= VOLUME_MAX)
        volume = stored_volume;
    game_audio_set_volume(volume_db(volume));
    ESP_LOGI(TAG, "PLAYER_VOLUME,level,%u", volume);
}

esp_err_t settings_ui_save(const char *key, uint8_t next, uint8_t previous)
{
    esp_err_t error = nvs_set_u8(settings, key, next);
    if (error) return error;
    error = nvs_commit(settings);
    if (error) {
        /* Prevent a later successful commit from applying this failed edit. */
        (void)nvs_set_u8(settings, key, previous);
        (void)nvs_commit(settings);
    }
    return error;
}

static void controller_settings(void)
{
    static const char *const connections[] = {"BLUETOOTH", "USB", "WIRED"};
    unsigned selected = 0;
    while (!screen_failed()) {
        char connection[40];
        snprintf(connection, sizeof connection, "CONNECTION: %s", connections[controller_saved()]);
        const char *items[] = {connection, "MAP BUTTONS"};
        int choice = menu_choose("CONTROLLER", "", items, 2, &selected, NULL);
        if (choice < 0) return;
        if (choice == 1) { input_remap(); continue; }
        unsigned transport = controller_saved();
        choice = menu_choose("CONNECTION", "", connections, 3, &transport, NULL);
        if (choice < 0 || (choice == (int)controller_saved() && choice == (int)controller_transport() && controller_running())) continue;
        if (choice == CONTROLLER_USB && !menu_confirm("USB CONTROLLER", "HOLD BOTH BUTTONS FOR SERIAL", "USE USB")) continue;
        if (controller_needs_restart((controller_transport_t)choice)) { (void)power_restart((controller_transport_t)choice); continue; }
        if (!screen_close()) return;
        esp_err_t error = controller_select((controller_transport_t)choice);
        if (error) menu_notice("CONTROLLER ERROR", "COULD NOT SWITCH CONTROLLER", controller_running() ? "PREVIOUS CONTROLLER KEPT" : "CHOOSE ONE AGAIN");
    }
}

static void sound_settings(void)
{
    unsigned selected = 0;
    while (!screen_failed()) {
        char sound[32], level[32];
        snprintf(sound, sizeof sound, "GAME SOUND: %s", sound_enabled ? "ON" : "OFF");
        snprintf(level, sizeof level, "VOLUME: %u", volume);
        const char *items[] = {sound, level}; int direction = 1;
        int choice = menu_choose("SOUND", "", items, 2, &selected, &direction);
        if (choice < 0) return;
        if (choice == 0) {
            if (settings_ui_save("sound", !sound_enabled, sound_enabled))
                menu_notice("SETTINGS ERROR", "COULD NOT SAVE SETTING", "PREVIOUS VALUE KEPT");
            else { sound_enabled = !sound_enabled; game_audio_set_enabled(sound_enabled); }
            continue;
        }
        /* Left lowers; right or A raises. Clamped rather than wrapping from loud to quiet. */
        unsigned next = direction < 0 ? (volume > 1 ? volume - 1u : 1u) : (volume < VOLUME_MAX ? volume + 1u : VOLUME_MAX);
        if (next == volume) continue;
        if (settings_ui_save("volume", (uint8_t)next, volume))
            menu_notice("SETTINGS ERROR", "COULD NOT SAVE VOLUME", "PREVIOUS VALUE KEPT");
        else {
            volume = (uint8_t)next;
            game_audio_set_volume(volume_db(volume));
            ESP_LOGI(TAG, "PLAYER_VOLUME,level,%u", volume);
        }
    }
}

static void fps_settings(void)
{
    unsigned selected = 0;
    while (!screen_failed()) {
        display_config_t config = display_config_get(); char label[32];
        snprintf(label, sizeof label, "SHOW FPS: %s", config.show_fps ? "ON" : "OFF");
        const char *items[] = {label};
        if (menu_choose("FPS", "", items, 1, &selected, NULL) < 0) return;
        if (settings_ui_save("show_fps", !config.show_fps, config.show_fps))
            menu_notice("SETTINGS ERROR", "COULD NOT SAVE SETTING", "PREVIOUS VALUE KEPT");
        else { config.show_fps = !config.show_fps; display_config_set(&config); }
    }
}

void settings_ui_open(void)
{
    unsigned selected = 0;
#ifdef INKBOY_GDEM_PLAYER
    const char *items[] = {"DISPLAY", "CONTROLLER", "SOUND"};
#else
    const char *items[] = {"DISPLAY", "CONTROLLER", "SOUND", "FPS"};
#endif
    while (!screen_failed()) {
        int choice = menu_choose("SETTINGS", "", items, sizeof items / sizeof items[0], &selected, NULL);
        if (choice < 0) return;
        if (choice == 0) video_ui_open();
        else if (choice == 1) controller_settings();
        else if (choice == 2) sound_settings();
        else fps_settings();
    }
}
