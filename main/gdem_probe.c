/* Plays a built-in ROM on the GDEM0189T61 without a controller or card. Serial: d dithered, g grayscale, s standard.
 * t moving patches, u and v the same with the 1.54-inch and the Default doses, held at the end. c and m run grids.
 * w compares 5 to 12 pulses to white, W shows a full-refresh white to compare with.
 * f <holds> <K>D> <K>L> <K>W> <D>K> <D>L> <D>W> <L>K> <L>D> <L>W> <W>K> <W>D> <W>L> <DKD> <LWL> <DWD> <LKL> <LDL> stops moving patches mid-flight.
 * Before those: b shade bars instead of the game, l two minutes instead of 20 s, 1-5 darkness. */
#include "fast_display.h"
#include "display_preset.h"
#include "gray_motion.h"
#include "gb_emulator.h"
#include "gb_video.h"
#include "latest_frame.h"
#include "screen.h"
#include "screen_draw.h"
#include "ws154_pins.h"
#include "ws154_power.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const uint8_t rom_start[] asm("_binary_probe_rom_start");
extern const uint8_t rom_end[] asm("_binary_probe_rom_end");

static bool show_bars;
static int64_t run_us = 20000000;
static latest_frame_t latest;

static void say(const char *text) { usb_serial_jtag_write_bytes(text, strlen(text), pdMS_TO_TICKS(1000)); }

static void emulate(void *unused)
{
    (void)unused;
    const int64_t epoch = esp_timer_get_time();
    for (uint32_t n = 1;; ++n) {
        if (!gb_emulator_frame(false)) { say("\r\nEMULATOR FAILED\r\n"); vTaskDelete(NULL); }
        latest_frame_publish(&latest, gb_emulator_pixels());
        const int64_t wait = epoch + (int64_t)gb_frame_time_us(n) - esp_timer_get_time();
        vTaskDelay(wait > 1000 ? pdMS_TO_TICKS(wait / 1000) : 1);
    }
}

/* White to black, left to right. Each row of bars reaches its shade from a different one. */
static void draw_bars(uint8_t *packed, unsigned step)
{
    const unsigned left = step < 12 ? 12 - step : 0;
    for (unsigned y = 0; y < 144; ++y) for (unsigned x = 0; x < 160; ++x) {
        const unsigned shade = (x / 40 + left * (y / 48 + 1)) & 3, shift = 2 * (x & 3);
        uint8_t *byte = packed + (y * 160 + x) / 4;
        *byte = (uint8_t)((*byte & ~(3u << shift)) | shade << shift);
    }
}

static unsigned patch_x(int64_t elapsed_us, char motion);

static unsigned convert(display_mode_t mode, uint8_t *panel, unsigned step, char motion)
{
    uint8_t *packed = screen_packed_image();
    if (motion) gray_motion_render(packed, patch_x((int64_t)step * 1000, motion));
    else if (show_bars) draw_bars(packed, step);
    else memcpy(packed, latest_frame_acquire(&latest), GB_PACKED_BYTES);
    if (mode != DISPLAY_GRAYSCALE) {
        fast_display_set_gray_game(NULL);
        return gb_video_convert_fast(screen_video(), packed, panel);
    }
    fast_display_set_gray_game(packed);
    return gb_video_prepare_gray(screen_video(), packed, panel);
}

static int freeze_args[18];
enum { FREEZE_SPEED = 60, FREEZE_X = 110 };

static void read_freeze_args(void)
{
    char text[80] = "";
    for (unsigned length = 0; length + 1 < sizeof text;) {
        if (!usb_serial_jtag_read_bytes(text + length, 1, pdMS_TO_TICKS(2000)) || text[length] == '\n') { text[length] = 0; break; }
        text[++length] = 0;
    }
    char *at = text;
    for (unsigned i = 0; i < 18; ++i) freeze_args[i] = strtol(at, &at, 10);
}

static unsigned patch_x(int64_t elapsed_us, char motion)
{
    if (motion != 'f') return gray_motion_x(elapsed_us);
    if (elapsed_us < 1000000) return 0;
    const unsigned x = (unsigned)((elapsed_us - 1000000) * FREEZE_SPEED / 1000000);
    return x < FREEZE_X ? x : FREEZE_X;
}

static void play(display_mode_t mode, char motion)
{
    uint8_t *panel = screen_panel();
    memset(screen_video(), 0, sizeof(gb_video_t));
    if (motion) screen_draw_gray_motion_labels(panel, 0, false);
    else screen_draw_hud(panel, BORDER_WHITE);
    /* Never redrawn during a run, so it shows how resting blacks hold up. */
    for (unsigned y = 0; y < 200; ++y) memset(panel + y * 25, 0, 2);
    convert(mode, panel, 0, motion);
    ssd1681_handle_t d = NULL;
    esp_err_t error = ESP_OK;
    if (mode == DISPLAY_GRAYSCALE) {
        gray_profile_t inherited = display_preset_default(DISPLAY_GRAYSCALE)->gray;
        if (motion == 'u') {
            static const uint8_t doses[4][4] = {{0, 2, 4, 7}, {4, 0, 2, 6}, {4, 3, 0, 5}, {7, 6, 3, 0}};
            memcpy(inherited.tuning.dose, doses, sizeof doses);
            inherited.adaptive.return_delta[GRAY_ROUTE_LWL] = 0;
            inherited.adaptive.return_delta[GRAY_ROUTE_DWD] = 0;
        }
        if (motion == 'f') {
            unsigned arg = 1;
            for (unsigned from = 0; from < 4; ++from) for (unsigned to = 0; to < 4; ++to)
                if (from != to) inherited.tuning.dose[from][to] = freeze_args[arg++];
            inherited.holds_lo = freeze_args[0] & 255;
            inherited.holds_hi = freeze_args[0] >> 8;
            inherited.adaptive.return_delta[GRAY_ROUTE_DKD] = freeze_args[13];
            inherited.adaptive.return_delta[GRAY_ROUTE_LWL] = freeze_args[14];
            inherited.adaptive.return_delta[GRAY_ROUTE_DWD] = freeze_args[15];
            inherited.adaptive.return_delta[GRAY_ROUTE_LKL] = freeze_args[16];
            inherited.adaptive.return_delta[GRAY_ROUTE_LDL] = freeze_args[17];
        }
        const gray_profile_t *profile = &inherited;
        error = fast_display_set_gray_config(&profile->tuning);
        if (!error) error = fast_display_set_gray_holds(gray_profile_holds(profile));
        if (!error) error = fast_display_set_gray_adaptive(&profile->adaptive);
        if (!error) error = fast_display_set_gray_strength(profile->strength);
        if (!error) error = fast_display_set_gray_immediate(profile->immediate);
    }
    if (!error) error = ssd1681_create(NULL, &d);
    if (!error) error = ssd1681_enable_continuous_play(d);
    if (!error) error = ssd1681_power_on(d);
    if (!error) error = fast_display_full(d, panel, mode);
    const int64_t start = esp_timer_get_time();
    int64_t next = start;
    unsigned images = 0, motion_state = 0, slots = 0;
    const bool freeze = motion == 'f';
    bool capture = motion == 'u' || motion == 'v';
    while (!error && esp_timer_get_time() - start < (freeze ? 1000000 + FREEZE_X * 1000000LL / FREEZE_SPEED : capture ? 6800000 : motion ? 20000000 : run_us)) {
        fast_display_wait_slot(d, next);
        next = fast_display_next_image(next, esp_timer_get_time());
        int64_t elapsed_us = esp_timer_get_time() - start;
        if (motion && !freeze) {
            unsigned state = gray_motion_state(elapsed_us);
            if (state != motion_state) {
                screen_draw_gray_motion_labels(panel, state, false);
                motion_state = state;
            }
        }
        if (convert(mode, panel, (unsigned)(elapsed_us / (motion ? 1000 : 400000)), motion)) ++images;
        ++slots;
        error = fast_display_update(d, panel);
    }
    const int64_t elapsed = esp_timer_get_time() - start;
    if (capture) {
        int64_t deadline = esp_timer_get_time() + 10000000;
        while (!error && fast_display_pending(d)) {
            if (esp_timer_get_time() >= deadline) { error = ESP_ERR_TIMEOUT; break; }
            fast_display_wait_slot(d, next);
            next = fast_display_next_image(next, esp_timer_get_time());
            error = fast_display_update(d, panel);
        }
    } else if (!error && !freeze) error = fast_display_finish(d, panel);
    const esp_err_t off = ssd1681_destroy(d);
    char line[120];
    snprintf(line, sizeof line, "\r\nRUN DONE mode=%d images=%u fps=%.1f slots=%.1f/s error=%d off=%d\r\n",
             mode, images, images * 1e6 / elapsed, slots * 1e6 / elapsed, error, off);
    say(line);
}

#include "gdem_probe_calibration.h"

void app_main(void)
{
    if (ws154_power_latch_on(WS154_BATTERY_LATCH)) return;
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(WS154_EPD_PWR);
    usb_serial_jtag_driver_config_t usb = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    if (usb_serial_jtag_driver_install(&usb)) return;
    esp_log_level_set("*", ESP_LOG_WARN);
    if (!gb_emulator_init(rom_start, (size_t)(rom_end - rom_start))) { say("\r\nROM REJECTED\r\n"); return; }
    latest_frame_seed(&latest, gb_emulator_pixels());
    bool started = false;
    for (;;) {
        uint8_t command = 0;
        say("\r\nPROBE READY\r\n");
        while (!usb_serial_jtag_read_bytes(&command, 1, pdMS_TO_TICKS(1000))) {}
        if (command == 'b') show_bars = true;
        if (command == 'l') run_us = 120000000;
        static const uint8_t vcom[] = {0x18, 0x20, 0x2a, 0x36, 0x44};
        if (command >= '1' && command <= '5') {
            if (ssd1681_gdem0189t61_vcom(vcom[command - '1'])) calibration_vcom = command - '0';
        }
        if (command == 'c' || command == 'm') { calibration_command(command == 'm'); continue; }
        if (command == 'w' || command == 'W') { calibration_whites(command == 'W'); continue; }
        if (!strchr("dgstuvf", command)) continue;
        bool motion = command == 't' || command == 'u' || command == 'v' || command == 'f';
        if (command == 'f') read_freeze_args();
        if (!motion && !started) started = xTaskCreatePinnedToCore(emulate, "gb_player", 8192, NULL, 4, NULL, 1) == pdPASS;
        play(command == 'g' || motion ? DISPLAY_GRAYSCALE : command == 's' ? DISPLAY_STANDARD : DISPLAY_DITHERED,
             motion ? command : 0);
    }
}
