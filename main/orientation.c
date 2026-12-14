#include "orientation.h"

static bool rotated;
static uint8_t reversed_pixels[256];

void orientation_set(bool value)
{
    rotated = value;
    for (unsigned b = 0; b < 256; ++b)
        reversed_pixels[b] = (uint8_t)(((b & 3) << 6) | ((b & 12) << 2) | ((b >> 2) & 12) | (b >> 6));
}

bool orientation_rotated(void) { return rotated; }

/* Rows and bytes both reverse, so the whole frame is one reversed byte array. */
void orientation_rotate_packed(uint8_t *dst, const uint8_t *src)
{
    for (unsigned i = 0; i < GB_PACKED_BYTES; ++i) dst[i] = reversed_pixels[src[GB_PACKED_BYTES - 1 - i]];
}
