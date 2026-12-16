/* Standalone, explicitly triggered GDEM0189T61 first light.
 * No custom LUT, voltage programming, touch or game initialization. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "driver/gpio.h"
#include "gdem_panel.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ws154_pins.h"
#include "ws154_power.h"

#define WIDTH 200
#define HEIGHT 152
#define FRAME_BYTES (WIDTH * HEIGHT / 8)
static const char *TAG = "gdem0189t61";
static uint8_t frame[FRAME_BYTES] __attribute__((aligned(4)));

static void pattern(void)
{
    memset(frame, 0xff, sizeof frame);
    for (unsigned y = 0; y < HEIGHT; ++y) {
        for (unsigned x = 0; x < WIDTH; ++x) {
            bool black = x < 2 || x >= WIDTH-2 || y < 2 || y >= HEIGHT-2
                || (x >= 8 && x < 30 && y >= 8 && y < 30)
                || (x >= 174 && x < 192 && y >= 8 && y < 14)
                || (x >= 186 && x < 192 && y >= 8 && y < 26)
                || (x >= 8 && x < 14 && y >= 130 && y < 144)
                || (x >= 8 && x < 26 && y >= 138 && y < 144)
                || (x >= 180 && x < 192 && y >= 132 && y < 144)
                || (x >= 60 && x < 140 && y >= 72 && y < 80 && (x/8)%2 == 0);
            if (black) frame[(y * WIDTH + x)/8] &= ~(0x80u >> (x%8));
        }
    }
}

static void usb_message(const char *message)
{
    usb_serial_jtag_write_bytes(message, strlen(message), pdMS_TO_TICKS(1000));
}


void app_main(void)
{
    esp_err_t err = ws154_power_latch_on(WS154_BATTERY_LATCH);
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(WS154_EPD_PWR);
    if (!err) err = gpio_set_level(WS154_EPD_PWR, 1);
    if (!err) err = gpio_set_direction(WS154_EPD_PWR, GPIO_MODE_OUTPUT);
    if (err) { ESP_LOGE(TAG, "Power setup failed: %s", esp_err_to_name(err)); return; }
    usb_serial_jtag_driver_config_t usb = {.tx_buffer_size=256, .rx_buffer_size=256};
    err = usb_serial_jtag_driver_install(&usb);
    if (err) { ESP_LOGE(TAG, "USB setup failed: %s", esp_err_to_name(err)); return; }
    ESP_LOGI(TAG, "Ready. Send P over USB serial to perform ONE full refresh.");
    usb_message("\r\nReady. Send P to perform one full refresh.\r\n");
    uint8_t ch;
    for (;;) {
        if (usb_serial_jtag_read_bytes(&ch, 1, pdMS_TO_TICKS(1000)) != 1) continue;
        if (ch == '?') usb_message("\r\nGDEM0189T61 first-light image ready; panel off. P refreshes once.\r\n");
        if (ch == 'P') break;
    }
    esp_reset_reason_t reason = esp_reset_reason();
    if (reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
        reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT || reason == ESP_RST_BROWNOUT) {
        ESP_LOGE(TAG, "Refusing refresh after fault reset");
        return;
    }
    pattern();
    err = gdem_panel_open();
    if (!err) err = gdem_panel_refresh(frame, true, false);
    esp_err_t shutdown = gdem_panel_close(err == ESP_OK);
    if (shutdown != ESP_OK) {
        ESP_LOGE(TAG, "Panel shutdown failed: %s", esp_err_to_name(shutdown));
        usb_message("\r\nPanel shutdown failed. Remove power and inspect the log.\r\n");
        return;
    }
    ESP_LOGI(TAG, "First light result: %s. Panel power off.", esp_err_to_name(err));
    usb_message(err ? "\r\nFirst light failed. Panel power off.\r\n"
                    : "\r\nFirst light complete. Panel power off.\r\n");
    /* Match the player power-off path. BOOT wakes the board without refreshing. */
    vTaskDelay(pdMS_TO_TICKS(1000));
    err = ws154_power_wake_on_low(WS154_BTN_BOOT);
    static const gpio_num_t held[] = {WS154_EPD_PWR, WS154_BATTERY_LATCH};
    if (!err) err = ws154_power_hold_for_deep_sleep(held, sizeof held / sizeof held[0]);
    if (err) {
        ESP_LOGE(TAG, "Could not prepare sleep: %s", esp_err_to_name(err));
        usb_message("\r\nSleep preparation failed. Remove power and inspect the log.\r\n");
        return;
    }
    ws154_power_wait_released(WS154_BTN_BOOT);
    esp_deep_sleep_start();
}
