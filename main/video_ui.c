#include "video_ui.h"
#include "display_config.h"
#include "display_preset.h"
#include "fast_display.h"
#include "game_session.h"
#include "gray_settings_ui.h"
#include "menu.h"
#include "preset_ui.h"
#include "screen.h"
#include "settings_ui.h"
#include "esp_log.h"
#ifdef INKBOY_GDEM_PLAYER
#include "gdem_darkness.h"
#endif
#include <stdio.h>

static const char *TAG = "player";
#define COUNT(array) (sizeof(array) / sizeof((array)[0]))
enum { LABEL_BYTES = 40, VALUES_MAX = 4 };

static const char *mode_label(unsigned value) { return display_config_mode_label((display_mode_t)value); }
static const char *border_label(unsigned value) { return display_config_border_name((game_border_t)value); }
static const char *graphics_label(unsigned value) { return display_config_graphics_name((graphics_t)value); }
static const char *switch_label(unsigned value) { return value ? "ON" : "OFF"; }

typedef const char *(*label_t)(unsigned value);
typedef struct { const char *name, *title, *key; unsigned flag, count; label_t label; } setting_t;

#ifdef INKBOY_GDEM_PLAYER
enum { BORDER_CHOICES = BORDER_WHITE + 1 };
#else
enum { BORDER_CHOICES = BORDER_COUNT };
#endif
static const setting_t MODE = {"MODE", "DISPLAY MODE", "display_mode", VIDEO_MODE, DISPLAY_MODE_COUNT, mode_label};
static const setting_t BORDER = {"BORDER", "GAME BORDER", "border", VIDEO_BORDER, BORDER_CHOICES, border_label};
static const setting_t GRAPHICS = {"GRAPHICS", "GRAPHICS", "graphics", VIDEO_GRAPHICS, GRAPHICS_COUNT, graphics_label};
static const setting_t SCENE_REFRESH = {"SCENE REFRESH", "SCENE REFRESH", "scene_refresh", VIDEO_SCENE_REFRESH, 2, switch_label};
_Static_assert((int)DISPLAY_MODE_COUNT <= (int)VALUES_MAX && (int)BORDER_COUNT <= (int)VALUES_MAX &&
               (int)GRAPHICS_COUNT <= (int)VALUES_MAX, "picker size");

static unsigned config_value(const display_config_t *c, unsigned flag)
{
    return flag == VIDEO_MODE ? (unsigned)c->mode : flag == VIDEO_BORDER ? (unsigned)c->border :
           flag == VIDEO_GRAPHICS ? (unsigned)c->graphics : c->scene_refresh;
}

static void config_assign(display_config_t *c, unsigned flag, unsigned value)
{
    if (flag == VIDEO_MODE) c->mode = (display_mode_t)value;
    else if (flag == VIDEO_BORDER) c->border = (game_border_t)value;
    else if (flag == VIDEO_GRAPHICS) c->graphics = (graphics_t)value;
    else c->scene_refresh = value != 0;
}

/* Custom is last, so leaving it out keeps the other values in place. */
static unsigned choices(const setting_t *setting, const display_config_t *config)
{
    return setting->count - (setting->flag == VIDEO_GRAPHICS && !config->custom_saved);
}

/* The rows that matter for this mode, in the same order for the global and per-game menus. */
static unsigned relevant_settings(const display_config_t *config, const setting_t *rows[4])
{
    unsigned count = 0;
    rows[count++] = &MODE;
    rows[count++] = &BORDER;
    if (config->mode == DISPLAY_GRAYSCALE) {
        rows[count++] = &GRAPHICS;
        if (display_config_recovery(config)) rows[count++] = &SCENE_REFRESH;
    }
    return count;
}

static bool save_global(const setting_t *setting, unsigned value)
{
    display_config_t next = display_config_get();
    const unsigned previous = config_value(&next, setting->flag);
    if (value == previous) return true;
    if (settings_ui_save(setting->key, (uint8_t)value, (uint8_t)previous)) {
        menu_notice("SETTINGS ERROR", "COULD NOT SAVE SETTING", "PREVIOUS VALUE KEPT");
        return false;
    }
    config_assign(&next, setting->flag, value);
    display_config_set(&next);
    ESP_LOGI(TAG, "PLAYER_SETTINGS,%s,%u", setting->key, value);
    return true;
}

static void change_global(const setting_t *setting)
{
    const display_config_t config = display_config_get();
    unsigned selected = config_value(&config, setting->flag);
    if (setting->count == 2) { (void)save_global(setting, !selected); return; }
    const char *items[VALUES_MAX];
    const unsigned count = choices(setting, &config);
    for (unsigned i = 0; i < count; ++i) items[i] = setting->label(i);
    int choice = menu_choose(setting->title, "", items, count, &selected, NULL);
    if (choice >= 0) (void)save_global(setting, (unsigned)choice);
}

static void dither_settings(void)
{
    unsigned selected = 0;
    while (!screen_failed()) {
        const display_config_t config = display_config_get(); char black[32], white[32];
        snprintf(black, sizeof black, "BLACK PULSES: %u", config.dither_black_pulses);
        snprintf(white, sizeof white, "WHITE PULSES: %u", config.dither_white_pulses);
        const char *items[] = {black, white}; int direction = 1;
        int choice = menu_choose("DITHERED TUNING", "", items, 2, &selected, &direction);
        if (choice < 0) return;
        display_preset_t next = *display_preset_active(DISPLAY_DITHERED);
        uint8_t *value = choice == 0 ? &next.black_pulses : &next.white_pulses;
        *value = (uint8_t)(1 + ((*value - 1 + (direction > 0 ? 1 : DITHER_PULSES_MAX - 1)) % DITHER_PULSES_MAX));
        if (preset_ui_activate(&next, true)) menu_notice("SETTINGS ERROR", "COULD NOT SAVE PULSES", "PREVIOUS VALUE KEPT");
        else ESP_LOGI(TAG, "PLAYER_DITHER_SETTINGS,black,%u,white,%u", next.black_pulses, next.white_pulses);
    }
}

typedef struct { const char *name; uint8_t values[5]; const char *labels[5]; unsigned count; } tuning_row_t;

static const tuning_row_t TUNING_ROWS[] = {
#ifdef INKBOY_GDEM_PLAYER
    {"BLACK PULSES", {1, 2, 4, 6}, {"1", "2", "4", "6"}, 4},
#else
    {"BLACK PULSES", {1, 2, 4}, {"1", "2", "4"}, 3},
#endif
    {"LIGHT RETURN", {4, 5, 6, 7, 8}, {"2", "2.5", "3", "3.5", "4"}, 5},
    {"DARK RETURN", {2, 3, 4}, {"1", "1.5", "2"}, 3},
    {"GROUPS", {2, 4, 8, 16}, {"2", "4", "8", "16"}, 4},
    {"TILE SIZE", {8, 16}, {"8", "16"}, 2},
    {"PATH MEMORY", {0, 1}, {"1 SEC", "UNTIL STILL"}, 2},
};
enum { TUNING_COUNT = COUNT(TUNING_ROWS) };

static unsigned tuning_value(const gray_recovery_tuning_t *t, unsigned row)
{
    const unsigned values[TUNING_COUNT] = {t->black_pulses, t->light_halves, t->dark_halves, t->groups, t->tile_edge, t->keep_paths};
    return values[row];
}

static void tuning_assign(gray_recovery_tuning_t *t, unsigned row, unsigned value)
{
    if (row == 5) { t->keep_paths = value != 0; return; }
    uint8_t *const fields[] = {&t->black_pulses, &t->light_halves, &t->dark_halves, &t->groups, &t->tile_edge};
    *fields[row] = (uint8_t)value;
}

static unsigned tuning_index(const gray_recovery_tuning_t *t, unsigned row)
{
    unsigned i = 0;
    while (i + 1 < TUNING_ROWS[row].count && TUNING_ROWS[row].values[i] != tuning_value(t, row)) ++i;
    return i;
}

/* Editing a built-in profile turns it into Custom. Only one Custom is kept. */
static void save_custom(const gray_recovery_tuning_t *tuning)
{
    display_config_t config = display_config_get();
    const bool editing = config.graphics == GRAPHICS_CUSTOM;
    if (!editing && config.custom_saved && !gray_recovery_tuning_equal(&config.custom, tuning) &&
        !menu_confirm("CUSTOM GRAPHICS", "REPLACE SAVED CUSTOM?", "REPLACE")) return;
    const graphics_t base = editing ? config.custom_base : config.graphics;
    if (settings_ui_save_recovery(tuning, base)) {
        menu_notice("SETTINGS ERROR", "COULD NOT SAVE SETTING", "PREVIOUS VALUE KEPT");
        return;
    }
    config.custom = *tuning;
    config.custom_base = base;
    config.custom_saved = true;
    display_config_set(&config);
    (void)save_global(&GRAPHICS, GRAPHICS_CUSTOM);
}

static void recovery_settings(void)
{
    unsigned selected = 0;
    while (!screen_failed()) {
        const display_config_t config = display_config_get();
        const gray_recovery_tuning_t *tuning = display_config_recovery(&config);
        if (!tuning) return;
        char labels[TUNING_COUNT][LABEL_BYTES], reset[LABEL_BYTES];
        const char *items[TUNING_COUNT + 1];
        for (unsigned i = 0; i < TUNING_COUNT; ++i) {
            snprintf(labels[i], LABEL_BYTES, "%s: %s", TUNING_ROWS[i].name, TUNING_ROWS[i].labels[tuning_index(tuning, i)]);
            items[i] = labels[i];
        }
        snprintf(reset, sizeof reset, "RESET TO %s", display_config_graphics_name(config.custom_base));
        items[TUNING_COUNT] = reset;
        const bool custom = config.graphics == GRAPHICS_CUSTOM;
        int choice = menu_choose("RECOVERY TUNING", "", items, TUNING_COUNT + custom, &selected, NULL);
        if (choice < 0) return;
        if (choice == TUNING_COUNT) {
            if (save_global(&GRAPHICS, config.custom_base)) selected = 0;
            continue;
        }
        const tuning_row_t *row = &TUNING_ROWS[choice];
        unsigned current = tuning_index(tuning, (unsigned)choice);
        int value = menu_choose(row->name, "", row->labels, row->count, &current, NULL);
        if (value < 0 || row->values[value] == tuning_value(tuning, (unsigned)choice)) continue;
        gray_recovery_tuning_t next = *tuning;
        tuning_assign(&next, (unsigned)choice, row->values[value]);
        save_custom(&next);
    }
}

static void advanced_settings(void)
{
    unsigned selected = 0;
    while (!screen_failed()) {
        const display_config_t config = display_config_get();
        const bool gray = config.mode == DISPLAY_GRAYSCALE;
        char preset[LABEL_BYTES], active[PRESET_NAME_MAX + 3];
        display_preset_active_label(config.mode, active, sizeof active);
        snprintf(preset, sizeof preset, "PANEL PRESET: %s", active);
        const char *items[] = {preset, "PANEL TUNING", "TRANSITION TEST", "RECOVERY TUNING"};
        const unsigned count = !gray ? 2 : display_config_recovery(&config) ? 4 : 3;
        int choice = menu_choose("ADVANCED DISPLAY", "", items, count, &selected, NULL);
        if (choice < 0) return;
        if (choice == 0) preset_ui_open();
        else if (choice == 1) { if (gray) gray_settings_ui_open(); else dither_settings(); }
        else if (choice == 2) gray_settings_ui_transition_test();
        else recovery_settings();
    }
}

#ifdef INKBOY_GDEM_PLAYER
static void darkness_settings(void)
{
    const char *items[GDEM_DARKNESS_LEVELS];
    for (unsigned i = 0; i < GDEM_DARKNESS_LEVELS; ++i) items[i] = gdem_darkness_name(i);
    unsigned selected = gdem_darkness();
    const int choice = menu_choose("DARKNESS", "", items, GDEM_DARKNESS_LEVELS, &selected, NULL);
    if (choice >= 0 && !gdem_darkness_save((unsigned)choice))
        menu_notice("SETTINGS ERROR", "COULD NOT SAVE SETTING", "PREVIOUS VALUE KEPT");
}
#endif

void video_ui_open(void)
{
    unsigned selected = 0;
    while (!screen_failed()) {
        const display_config_t config = display_config_get();
        const setting_t *rows[4];
        const unsigned count = relevant_settings(&config, rows);
        char labels[4][LABEL_BYTES];
        const char *items[6];
        for (unsigned i = 0; i < count; ++i) {
            snprintf(labels[i], LABEL_BYTES, "%s: %s", rows[i]->name, rows[i]->label(config_value(&config, rows[i]->flag)));
            items[i] = labels[i];
        }
        unsigned shown = count;
#ifdef INKBOY_GDEM_PLAYER
        char darkness[LABEL_BYTES];
#endif
        if (config.mode != DISPLAY_STANDARD) {
#ifdef INKBOY_GDEM_PLAYER
            snprintf(darkness, sizeof darkness, "DARKNESS: %s", gdem_darkness_name(gdem_darkness()));
            items[shown++] = darkness;
#endif
            items[shown++] = "ADVANCED";
        }
        int choice = menu_choose("DISPLAY", "", items, shown, &selected, NULL);
        if (choice < 0) return;
        if ((unsigned)choice < count) change_global(rows[choice]);
        else if ((unsigned)choice + 1 == shown) advanced_settings();
#ifdef INKBOY_GDEM_PLAYER
        else darkness_settings();
#endif
    }
}

static void save_game(const game_video_t *video)
{
    if (game_session_set_video(video)) menu_notice("SETTINGS ERROR", "COULD NOT SAVE TO THE CARD", "PREVIOUS VALUE KEPT");
}

static void change_game(const setting_t *setting)
{
    const display_config_t global = display_config_get(), config = display_config_for_game();
    game_video_t video = display_config_game_video();
    char inherit[LABEL_BYTES];
    snprintf(inherit, sizeof inherit, "GLOBAL: %s", setting->label(config_value(&global, setting->flag)));
    const char *items[VALUES_MAX + 1] = {inherit};
    const unsigned count = choices(setting, &global);
    for (unsigned i = 0; i < count; ++i) items[i + 1] = setting->label(i);
    unsigned selected = video.overrides & setting->flag ? config_value(&config, setting->flag) + 1 : 0;
    int choice = menu_choose(setting->title, "", items, count + 1, &selected, NULL);
    if (choice < 0) return;
    if (choice == 0) video.overrides &= ~setting->flag;
    else {
        display_config_t next = config;
        config_assign(&next, setting->flag, (unsigned)choice - 1);
        video = (game_video_t){.overrides = video.overrides | setting->flag, .mode = next.mode, .border = next.border,
                               .graphics = next.graphics, .scene_refresh = next.scene_refresh};
    }
    save_game(&video);
}

void video_ui_open_game(void)
{
    unsigned selected = 0;
    while (!screen_failed()) {
        const display_config_t config = display_config_for_game();
        const unsigned overrides = display_config_game_video().overrides;
        const setting_t *rows[4];
        const unsigned count = relevant_settings(&config, rows);
        char labels[4][LABEL_BYTES];
        const char *items[5];
        for (unsigned i = 0; i < count; ++i) {
            snprintf(labels[i], LABEL_BYTES, "%s: %s%s", rows[i]->name, rows[i]->label(config_value(&config, rows[i]->flag)),
                     overrides & rows[i]->flag ? " *" : "");
            items[i] = labels[i];
        }
        items[count] = "USE GLOBAL SETTINGS";
        int choice = menu_choose("VIDEO SETTINGS", game_session_name(), items, count + (overrides != 0), &selected, NULL);
        if (choice < 0) return;
        if ((unsigned)choice < count) { change_game(rows[choice]); continue; }
        save_game(&(game_video_t){0});
        selected = 0;
    }
}
