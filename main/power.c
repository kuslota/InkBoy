#include "power.h"
#include "ws154_pins.h"
#include "controller.h"
#include "game_audio.h"
#include "game_session.h"
#include "game_storage.h"
#include "menu.h"
#include "screen.h"
#include "ws154_power.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "driver/gpio.h"

static const char *TAG = "player";

void power_off(void)
{
    if (!game_session_ensure_saved()) return;
    esp_err_t error = ws154_power_wake_on_low(WS154_BTN_BOOT);
    if (!error) error = game_storage_close();
    if (error) { menu_notice("POWER ERROR", "COULD NOT PREPARE SLEEP", "TRY AGAIN"); return; }
    if (!screen_message("OFF", "GAME PROGRESS SAVED", "PRESS BOOT TO TURN ON", "SAFE TO REMOVE SD CARD")) return;
    /* Panel supply is active-low: keep it off. Keep the battery latch on for BOOT wake. */
    static const gpio_num_t held[] = {WS154_EPD_PWR, WS154_BATTERY_LATCH};
    if (ws154_power_hold_for_deep_sleep(held, sizeof(held) / sizeof(held[0]))) {
        menu_notice("POWER ERROR", "COULD NOT HOLD POWER STATE", "TRY AGAIN"); return;
    }
    ws154_power_wait_released(WS154_BTN_BOOT);
    game_audio_shutdown();
    ESP_LOGI(TAG, "PLAYER_OFF,saved,1,wake,BOOT");
    esp_deep_sleep_start();
}

bool power_restart(controller_transport_t transport)
{
    if (!game_session_ensure_saved()) return false;
    const controller_transport_t previous = controller_saved();
    esp_err_t error = controller_save(transport);
    if (!error && (error = game_storage_close())) (void)controller_save(previous);
    if (error) { menu_notice("RESTART ERROR", "COULD NOT SWITCH CONTROLLER", "PREVIOUS CONTROLLER KEPT"); return false; }
    game_audio_shutdown();
    (void)screen_close();
    /* The latch is released again by ws154_power_latch_on() at boot; unheld, the battery may cut out during the reset. */
    (void)gpio_hold_en(WS154_BATTERY_LATCH);
    ESP_LOGI(TAG, "PLAYER_RESTART,controller,%d", (int)transport);
    esp_restart();
    return true;
}

esp_err_t power_enable_battery(void)
{
    const esp_err_t error = ws154_power_latch_on(WS154_BATTERY_LATCH);
    if (!error) ESP_LOGI(TAG, "PLAYER_BATTERY_LATCH,gpio,17,level,1");
    return error;
}
