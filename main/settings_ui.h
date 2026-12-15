#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "display_config.h"
#include "nvs.h"

void settings_ui_init(nvs_handle_t settings);
void settings_ui_load_display(void);
void settings_ui_load_toggles(void);
bool settings_ui_sound_enabled(void);
/* Puts `previous` back if the write cannot be committed. */
esp_err_t settings_ui_save(const char *key, uint8_t next, uint8_t previous);
esp_err_t settings_ui_save_recovery(const gray_recovery_tuning_t *tuning, graphics_t base);
void settings_ui_open(void);
