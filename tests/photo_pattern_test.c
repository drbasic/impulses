#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "photo_pattern.h"

int main(void)
{
    assert(photo_rgb(0, 0, 0) == PHOTO_BRIGHTNESS << 16);
    assert(photo_rgb(0, 1, 0) == PHOTO_BRIGHTNESS);
    for (uint32_t lane = 0; lane < 2; ++lane) {
        for (uint32_t index = 0; index < 511; ++index) {
            uint32_t decoded = 0;
            for (uint32_t stage = 1; stage < PHOTO_STAGES; ++stage) {
                uint32_t rgb = photo_rgb(stage, lane, index);
                uint32_t r = (rgb >> 16) & 255u;
                uint32_t g = (rgb >> 8) & 255u;
                uint32_t b = rgb & 255u;
                assert((r == 0 || r == PHOTO_BRIGHTNESS) &&
                       (g == 0 || g == PHOTO_BRIGHTNESS) &&
                       (b == 0 || b == PHOTO_BRIGHTNESS));
                uint32_t code = (r != 0) | ((g != 0) << 1) | ((b != 0) << 2);
                decoded |= code << ((stage - 1) * 3);
            }
            assert(decoded == index + 1);
        }
    }
    puts("Photo IDs: PASS (1..511, both lanes)");
}
