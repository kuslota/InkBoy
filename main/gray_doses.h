#pragma once
#include "gray_plan.h"

/* Doses for the pixels one recovery starts or releases in this update. Masks are
 * native 160x144 packed images using the low bit of each two-bit field. */
typedef struct {
    const uint8_t *launched, *released;
    const uint8_t *returning[2]; /* released one and two updates ago */
    uint8_t black, light_halves, dark_halves;
} gray_doses_t;

typedef struct { uint8_t *black, *white, *follow_black, *follow_white; } gray_scans_t;
typedef enum { GRAY_DOSE_LAUNCH, GRAY_DOSE_RELEASE, GRAY_DOSE_RETURN } gray_dose_step_t;

/* Black then white in one slot measured about 1.5 spaced white pulses. The planner
 * counts only the white one, so this replaces a pixel's last pulse. */
static inline void gray_dose_late_white(const gray_scans_t *s, unsigned byte, uint8_t bit)
{
    s->black[byte] |= bit;
    s->white[byte] &= (uint8_t)~bit;
    s->follow_black[byte] &= (uint8_t)~bit;
    s->follow_white[byte] |= bit;
}

static inline void gray_dose_return(gray_pixel_t *v, bool half, const gray_scans_t *s, unsigned byte, uint8_t bit)
{
    if (half && v->remaining == 1) gray_dose_late_white(s, byte, bit);
    /* A paired preset already scheduled a second white pulse. */
    else if (half || v->remaining == 1) s->follow_white[byte] &= (uint8_t)~bit;
}

static inline void gray_dose_pixel(gray_plan_t *p, unsigned i, const gray_doses_t *d,
                                   gray_dose_step_t step, const gray_scans_t *s)
{
    gray_pixel_t *v = &p->pixel[i];
    if (!v->remaining) return;
    const unsigned byte = i / 8;
    const uint8_t bit = 128u >> (i % 8);
    if (step == GRAY_DOSE_LAUNCH) {
        if (v->target == 0) {
            v->remaining = d->black;
            if (v->remaining == 1) s->follow_black[byte] &= (uint8_t)~bit;
        }
        return;
    }
    if (v->target != 1 && v->target != 2) return;
    const unsigned halves = v->target == 2 ? d->light_halves : d->dark_halves;
    if (step == GRAY_DOSE_RELEASE) v->remaining = halves / 2;
    if (step == GRAY_DOSE_RELEASE || halves & 1) gray_dose_return(v, halves & 1, s, byte, bit);
}

static inline unsigned gray_fill_first(unsigned source) { return (source * 5 + 3) / 4; }

static inline void gray_doses_mask(gray_plan_t *p, const uint8_t *mask, const gray_doses_t *d,
                                  gray_dose_step_t step, const gray_scans_t *s)
{
    const game_view_t view = game_view_or_classic(p->view);
    const bool fill = view.width != 160;
    for (unsigned b = 0; b < GAME_VIEW_PACKED_ROW * 144; ++b) {
        for (unsigned bits = mask[b]; bits; bits &= bits - 1) {
            unsigned x = b % GAME_VIEW_PACKED_ROW * 4 + __builtin_ctz(bits) / 2, y = b / GAME_VIEW_PACKED_ROW;
            unsigned x0 = fill ? gray_fill_first(x) : x, x1 = fill ? gray_fill_first(x + 1) : x + 1;
            unsigned y0 = fill ? gray_fill_first(y) : y, y1 = fill ? gray_fill_first(y + 1) : y + 1;
            for (unsigned py = y0; py < y1; ++py)
                for (unsigned px = x0; px < x1; ++px)
                    gray_dose_pixel(p, (view.y + py) * 200 + view.x + px, d, step, s);
        }
    }
}

static inline unsigned gray_return_updates(unsigned halves) { return halves & 1 ? halves / 2 - 1 : 0; }

static inline void gray_doses_apply(gray_plan_t *p, const gray_doses_t *d, const gray_scans_t *s)
{
    if (d->launched) gray_doses_mask(p, d->launched, d, GRAY_DOSE_LAUNCH, s);
    if (d->released) gray_doses_mask(p, d->released, d, GRAY_DOSE_RELEASE, s);
    for (unsigned k = 0; k < gray_return_updates(d->light_halves); ++k)
        if (d->returning[k]) gray_doses_mask(p, d->returning[k], d, GRAY_DOSE_RETURN, s);
}

/* Applies to the next paired plan only: later updates must not refill a partly delivered dose. */
void gray_doses_use_once(gray_doses_t doses);
