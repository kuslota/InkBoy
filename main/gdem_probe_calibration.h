/* GDEM probe only. All patches go through the gameplay grayscale planner. */
#include "gray_config.h"
#include <stdlib.h>

enum { K = 0, D = 1, L = 2, W = 3 };
static uint8_t calibration_pixels[GB_PACKED_BYTES];
static unsigned calibration_vcom = 4; /* Driver factory VCOM is choice 4. */

static void calibration_put(unsigned x, unsigned y, unsigned shade)
{
    uint8_t *p = &calibration_pixels[(y * 160 + x) / 4];
    unsigned shift = 2 * (x & 3);
    *p = (*p & ~(3u << shift)) | ((3u - shade) << shift);
}

/* The four left columns stay as settled references. Other columns are staged
 * independently so a single global planner configuration can serve each dose. */
static void calibration_paint(unsigned phase, unsigned columns)
{
    static const unsigned source[8] = {W,W,K,K,D,L,D,L};
    static const unsigned target[8] = {D,L,D,L,L,D,D,L};
    for (unsigned y = 0; y < 144; ++y) for (unsigned x = 0; x < 160; ++x) {
        unsigned col = x / 16, row = y / 18, shade;
        if (col < 4) shade = col;
        else if (phase == 0) shade = source[row];
        else if (row >= 6) {
            if (phase == 1) shade = source[row];
            else if (phase == 2) shade = row == 6 ? K : W;
            else shade = col - 4 < columns ? target[row] : (row == 6 ? K : W);
        } else shade = col - 4 < columns ? target[row] : source[row];
        calibration_put(x, y, shade);
    }
}

/* Matched controls remain at their black-origin destination throughout the
 * test. Test columns follow the requested source and return histories. */
static void calibration_matched_paint(unsigned phase)
{
    static const unsigned source[8] = {W,W,D,L,D,L,D,L};
    static const unsigned target[8] = {D,L,D,L,L,D,D,L};
    static const unsigned via[8] = {W,W,W,K,D,L,K,W};
    static const bool test[6] = {true,false,false,true,true,false};
    for (unsigned y = 0; y < 144; ++y) for (unsigned x = 0; x < 160; ++x) {
        unsigned col = x / 16, row = y / 18, shade;
        if (col < 4) shade = col;
        else if (!test[col - 4]) shade = target[row];
        else if (phase == 0) shade = source[row];
        else if (phase == 1) shade = via[row];
        else shade = target[row];
        calibration_put(x, y, shade);
    }
}

static esp_err_t calibration_settle(ssd1681_handle_t d, uint8_t *panel,
                                    const char *stage, int64_t deadline)
{
    gb_video_prepare_gray(screen_video(), calibration_pixels, panel);
    unsigned updates = 0, scans = 0;
    int64_t next = 0;
    do {
        if (esp_timer_get_time() >= deadline || updates >= 120) return ESP_ERR_TIMEOUT;
        fast_display_wait_slot(d, next);
        next = fast_display_next_image(next, esp_timer_get_time());
        esp_err_t err = fast_display_update(d, panel);
        if (err) return err;
        scans += fast_display_gray_last_scans();
        ++updates;
    } while (fast_display_pending(d));
    char line[128];
    snprintf(line, sizeof line, "\r\nCAL_STAGE %s updates=%u scans=%u\r\n", stage, updates, scans);
    say(line);
    return ESP_OK;
}

static unsigned calibration_dose(unsigned base, int offset)
{
    int n = (int)base + offset;
    return n < 1 ? 1 : n > GRAY_DOSE_MAX ? GRAY_DOSE_MAX : (unsigned)n;
}

static void calibration_command(bool matched)
{
    char input[96] = {0};
    unsigned len = 0;
    say(matched ? "\r\nMATCH_INPUT: BD BL WD WL DL LD HOLD 0 [DKD LWL DWD LKL] (decimal)\r\n"
                : "\r\nCAL_INPUT: BD BL WD WL DL LD HOLD SPAN (decimal)\r\n");
    while (len < sizeof input - 1) {
        uint8_t c;
        if (!usb_serial_jtag_read_bytes(&c, 1, pdMS_TO_TICKS(10000))) return;
        if (c == '\n' || c == '\r') {
            if (len) break;
        } else input[len++] = c;
    }
    unsigned bd, bl, wd, wl, dl, ld, holds, span;
    int dkd=0, lwl=0, dwd=0, lkl=0, consumed=0;
    char extra;
    int fields = sscanf(input, " %u %u %u %u %u %u %u %u %n",
                        &bd,&bl,&wd,&wl,&dl,&ld,&holds,&span,&consumed);
    if (fields == 8 && input[consumed]) {
        int n = matched ? sscanf(input + consumed, "%d %d %d %d %c",
                                 &dkd,&lwl,&dwd,&lkl,&extra) : 0;
        if (n != 4) fields = 0;
        else fields = 12;
    }
    if (len == sizeof input - 1 ||
        (fields != 8 && !(matched && fields == 12)) ||
        (matched && span != 0) ||
        dkd < -3 || dkd > 3 || lwl < -3 || lwl > 3 ||
        dwd < -3 || dwd > 3 || lkl < -3 || lkl > 3 ||
        bd < 1 || bd > 12 || bl < 1 || bl > 12 || wd < 1 || wd > 12 ||
        wl < 1 || wl > 12 || dl < 1 || dl > 12 || ld < 1 || ld > 12 ||
        !gray_hold_valid(holds) || span > 2) {
        say("\r\nCAL_INVALID\r\n");
        return;
    }
    gray_config_t base = display_preset_default(DISPLAY_GRAYSCALE)->gray.tuning;
    base.dose[K][D]=bd; base.dose[K][L]=bl;
    base.dose[W][D]=wd; base.dose[W][L]=wl;
    base.dose[D][L]=dl; base.dose[L][D]=ld;
    esp_err_t error = fast_display_set_gray_config(&base);
    if (!error) error = fast_display_set_gray_holds(holds);
    gray_adaptive_t adaptive = GRAY_ADAPTIVE_DEFAULT;
    if (matched && fields == 12) {
        adaptive.return_delta[GRAY_ROUTE_DKD]=dkd;
        adaptive.return_delta[GRAY_ROUTE_LWL]=lwl;
        adaptive.return_delta[GRAY_ROUTE_DWD]=dwd;
        adaptive.return_delta[GRAY_ROUTE_LKL]=lkl;
    }
    if (!error && matched) error = fast_display_set_gray_adaptive(&adaptive);
    uint8_t *panel = screen_panel();
    memset(panel, 0, SSD1681_FRAME_BYTES);
    memset(screen_video(), 0, sizeof(gb_video_t));
    memset(calibration_pixels, 0xff, sizeof calibration_pixels);
    fast_display_set_gray_game(calibration_pixels);
    ssd1681_handle_t d = NULL;
    const int64_t deadline = esp_timer_get_time() + 120000000;
    if (!error) error = ssd1681_create(NULL, &d);
    if (!error) error = ssd1681_enable_continuous_play(d);
    if (!error) error = ssd1681_power_on(d);
    if (!error) error = fast_display_full(d, panel, DISPLAY_GRAYSCALE);
    char line[160];
    snprintf(line, sizeof line, "\r\nCAL_BEGIN BD=%u BL=%u WD=%u WL=%u DL=%u LD=%u HOLD=%u SPAN=%u VCOM_CHOICE=%u\r\n",
             bd,bl,wd,wl,dl,ld,holds,span,calibration_vcom);
    say(line);
    if (matched) {
        snprintf(line, sizeof line, "\r\nMATCH_DELTAS DKD=%d LWL=%d DWD=%d LKL=%d\r\n",
                 adaptive.return_delta[GRAY_ROUTE_DKD], adaptive.return_delta[GRAY_ROUTE_LWL],
                 adaptive.return_delta[GRAY_ROUTE_DWD], adaptive.return_delta[GRAY_ROUTE_LKL]);
        say(line);
    }
    if (!error && matched) {
        calibration_matched_paint(0);
        error = calibration_settle(d, panel, "matched_sources_and_controls", deadline);
        if (!error) {
            calibration_matched_paint(1);
            error = calibration_settle(d, panel, "matched_intermediates", deadline);
        }
        if (!error) {
            calibration_matched_paint(2);
            error = calibration_settle(d, panel, "matched_targets", deadline);
        }
    } else if (!error) {
        calibration_paint(0, 0);
        error = calibration_settle(d, panel, "sources", deadline);
    }
    /* Each column uses the same dose offset for all six routes. Duplicate
     * zero columns check repeatability; span zero tests the baseline together. */
    const int offsets[6] = {-(int)span, -(int)((span+1)/2), 0, 0,
                           (int)((span+1)/2), (int)span};
    for (unsigned pass = 0; pass < 2 && !error && !matched; ++pass) {
        if (pass) {
            calibration_paint(2, 6);
            error = calibration_settle(d, panel, "reversal_sources", deadline);
        }
        for (unsigned col = 0; col < (span ? 6u : 1u) && !error; ++col) {
            gray_config_t c = base;
            int o = offsets[col];
            c.dose[K][D]=calibration_dose(bd,o); c.dose[K][L]=calibration_dose(bl,o);
            c.dose[W][D]=calibration_dose(wd,o); c.dose[W][L]=calibration_dose(wl,o);
            c.dose[D][L]=calibration_dose(dl,o); c.dose[L][D]=calibration_dose(ld,o);
            error = fast_display_set_gray_config(&c);
            if (error) break;
            calibration_paint(pass ? 3 : 1, span ? col+1 : 6);
            snprintf(line, sizeof line, "%s_%u offset=%d BD=%u BL=%u WD=%u WL=%u DL=%u LD=%u",
                     pass ? "return" : "direct", col+1,o,c.dose[K][D],c.dose[K][L],
                     c.dose[W][D],c.dose[W][L],c.dose[D][L],c.dose[L][D]);
            error = calibration_settle(d, panel, line, deadline);
        }
    }
    /* Do not full-refresh: it would destroy the settled grayscale result. */
    const esp_err_t off = ssd1681_destroy(d);
    fast_display_set_gray_game(NULL);
    if (matched) (void)fast_display_set_gray_adaptive(&(gray_adaptive_t)GRAY_ADAPTIVE_DEFAULT);
    (void)fast_display_set_gray_config(&(gray_config_t)GRAY_CONFIG_DEFAULT);
    (void)fast_display_set_gray_holds(GRAY_HOLDS_DEFAULT);
    snprintf(line, sizeof line, "\r\nCAL_DONE error=%d off=%d\r\n", error, off);
    say(line);
}

/* Eight columns, 5..12 pulses to white. Rows reach white from K, from D, from L, and from W by way of K. */
static void calibration_whites(bool blank)
{
    uint8_t *panel = screen_panel();
    memset(panel, 0xff, SSD1681_FRAME_BYTES);
    memset(screen_video(), 0, sizeof(gb_video_t));
    const display_preset_t *preset = display_preset_default(DISPLAY_GRAYSCALE);
    gray_config_t config = preset->gray.tuning;
    (void)fast_display_set_gray_config(&config);
    (void)fast_display_set_gray_holds(gray_profile_holds(&preset->gray));
    (void)fast_display_set_gray_adaptive(&(gray_adaptive_t){0});
    memset(calibration_pixels, 0xff, sizeof calibration_pixels);
    fast_display_set_gray_game(blank ? NULL : calibration_pixels);
    if (!blank) gb_video_prepare_gray(screen_video(), calibration_pixels, panel);
    ssd1681_handle_t d = NULL;
    const int64_t deadline = esp_timer_get_time() + 60000000;
    esp_err_t error = ssd1681_create(NULL, &d);
    if (!error) error = ssd1681_enable_continuous_play(d);
    if (!error) error = ssd1681_power_on(d);
    if (!error) error = fast_display_full(d, panel, DISPLAY_GRAYSCALE);
    if (!blank && !error) {
        static const uint8_t before[4] = {K, D, L, W};
        for (unsigned y = 0; y < 144; ++y) for (unsigned x = 0; x < 160; ++x) calibration_put(x, y, before[y / 36]);
        config.dose[K][W] = 12;
        (void)fast_display_set_gray_config(&config);
        error = calibration_settle(d, panel, "sources", deadline);
        for (unsigned y = 108; y < 144; ++y) for (unsigned x = 0; x < 160; ++x) calibration_put(x, y, K);
        if (!error) error = calibration_settle(d, panel, "w_to_k", deadline);
        for (unsigned col = 0; col < 8 && !error; ++col) {
            config.dose[K][W] = config.dose[D][W] = config.dose[L][W] = 5 + col;
            (void)fast_display_set_gray_config(&config);
            for (unsigned y = 0; y < 144; ++y) for (unsigned x = col * 20; x < col * 20 + 20; ++x) calibration_put(x, y, W);
            error = calibration_settle(d, panel, "white", deadline);
        }
    }
    const esp_err_t off = ssd1681_destroy(d);
    fast_display_set_gray_game(NULL);
    char line[80];
    snprintf(line, sizeof line, "\r\nRUN DONE whites error=%d off=%d\r\n", error, off);
    say(line);
}
