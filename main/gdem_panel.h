#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#define GDEM_WIDTH 200
#define GDEM_HEIGHT 152
#define GDEM_FRAME_BYTES (GDEM_WIDTH * GDEM_HEIGHT / 8)
esp_err_t gdem_panel_open(void);
esp_err_t gdem_panel_refresh(const uint8_t *wire_frame, bool full, bool seed_previous);
esp_err_t gdem_panel_close(bool success);
