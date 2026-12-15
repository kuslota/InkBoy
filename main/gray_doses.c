#include "gray_doses.h"

static gray_doses_t doses;

void gray_doses_use_once(gray_doses_t next) { doses = next; }

/* The planner is shared with other devices and has no per-pixel dose input, so the linker wraps it. */
unsigned __real_gray_plan_parallel_prepare_pair(gray_plan_t *, const uint8_t *, const uint8_t *,
    uint8_t *, uint8_t *, uint8_t *, uint8_t *, unsigned);
unsigned __wrap_gray_plan_parallel_prepare_pair(gray_plan_t *p, const uint8_t *binary,
    const uint8_t *game, uint8_t *black, uint8_t *white, uint8_t *fb, uint8_t *fw, unsigned holds);
unsigned __wrap_gray_plan_parallel_prepare_pair(gray_plan_t *p, const uint8_t *binary,
    const uint8_t *game, uint8_t *black, uint8_t *white, uint8_t *fb, uint8_t *fw, unsigned holds)
{
    unsigned driven = __real_gray_plan_parallel_prepare_pair(p, binary, game, black, white, fb, fw, holds);
    gray_doses_apply(p, &doses, &(gray_scans_t){black, white, fb, fw});
    doses = (gray_doses_t){0};
    return driven;
}
