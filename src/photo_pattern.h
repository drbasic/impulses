#ifndef PHOTO_PATTERN_H
#define PHOTO_PATTERN_H

#include <stdint.h>

#define PHOTO_BRIGHTNESS 16u
#define PHOTO_STAGES 4u
#define PHOTO_HOLD_MS 15000u

/* Stage 0 identifies the lane: A7 red, A6 blue.
 * Stages 1..3 encode index+1, three bits per photo: R=1, G=2, B=4.
 * Numbering starts at 1 at DIN; zero is reserved for missing/unlit pixels.
 */
static inline uint32_t photo_rgb(uint32_t stage, uint32_t lane, uint32_t index)
{
    if (stage == 0u) {
        return lane == 0u ? PHOTO_BRIGHTNESS << 16 : PHOTO_BRIGHTNESS;
    }
    uint32_t code = ((index + 1u) >> ((stage - 1u) * 3u)) & 7u;
    return ((code & 1u) ? PHOTO_BRIGHTNESS << 16 : 0u) |
           ((code & 2u) ? PHOTO_BRIGHTNESS << 8 : 0u) |
           ((code & 4u) ? PHOTO_BRIGHTNESS : 0u);
}

#endif
