#ifndef ANCHOR_PATTERN_H
#define ANCHOR_PATTERN_H

#include <stdint.h>

#define ANCHOR_SPACING 16u
#define ANCHOR_BRIGHTNESS 16u

/* A stationary, single-photo code every 16 LEDs:
 * marker (A7 white, A6 green), then five bits of group+1, LSB first.
 * Red = 1, blue = 0; all other LEDs are dark.
 * Marker number in 1-based LED numbering: 16 * group + 1.
 */
static inline uint32_t anchor_rgb(uint32_t lane, uint32_t index)
{
    uint32_t offset = index % ANCHOR_SPACING;
    if (offset == 0u) {
        return lane == 0u ? ANCHOR_BRIGHTNESS * 0x010101u
                          : ANCHOR_BRIGHTNESS << 8;
    }
    if (offset <= 5u) {
        uint32_t group_code = index / ANCHOR_SPACING + 1u;
        return (group_code & (1u << (offset - 1u)))
               ? ANCHOR_BRIGHTNESS << 16 : ANCHOR_BRIGHTNESS;
    }
    return 0u;
}

#endif
