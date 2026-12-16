#include "gdem_darkness.h"
#include "settings_ui.h"
#include "ssd1681_fast.h"
#include "esp_log.h"

enum { FACTORY_LEVEL = 3 };
static const uint8_t VCOM[GDEM_DARKNESS_LEVELS] = {0x18, 0x20, 0x2a, 0x36, 0x44};
static unsigned current = FACTORY_LEVEL;

static void apply(unsigned level)
{
    current = level;
    (void)ssd1681_gdem0189t61_vcom(VCOM[level]);
    ESP_LOGI("player", "PLAYER_DARKNESS,level,%u,vcom,%u", level, VCOM[level]);
}

void gdem_darkness_load(nvs_handle_t settings)
{
    uint8_t stored;
    const bool saved = nvs_get_u8(settings, "darkness", &stored) == ESP_OK && stored < GDEM_DARKNESS_LEVELS;
    apply(saved ? stored : FACTORY_LEVEL);
}

unsigned gdem_darkness(void) { return current; }

const char *gdem_darkness_name(unsigned level)
{
    static const char *const names[GDEM_DARKNESS_LEVELS] = {"1 LIGHTEST", "2", "3", "4 FACTORY", "5 DARKEST"};
    return names[level < GDEM_DARKNESS_LEVELS ? level : FACTORY_LEVEL];
}

bool gdem_darkness_save(unsigned level)
{
    if (level >= GDEM_DARKNESS_LEVELS) return false;
    if (level == current) return true;
    if (settings_ui_save("darkness", (uint8_t)level, (uint8_t)current)) return false;
    apply(level);
    return true;
}
