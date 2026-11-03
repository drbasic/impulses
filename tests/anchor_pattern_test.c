#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "anchor_pattern.h"

int main(void)
{
    for (uint32_t lane = 0; lane < 2; ++lane) {
        for (uint32_t group = 0; group < 18; ++group) {
            uint32_t start = group * ANCHOR_SPACING;
            uint32_t marker = anchor_rgb(lane, start);
            assert(marker == (lane == 0 ? ANCHOR_BRIGHTNESS * 0x010101u
                                        : ANCHOR_BRIGHTNESS << 8));
            uint32_t decoded = 0;
            for (uint32_t bit = 0; bit < 5; ++bit) {
                uint32_t rgb = anchor_rgb(lane, start + bit + 1);
                assert(rgb == ANCHOR_BRIGHTNESS << 16 || rgb == ANCHOR_BRIGHTNESS);
                decoded |= (rgb == ANCHOR_BRIGHTNESS << 16) << bit;
            }
            assert(decoded == group + 1);
            for (uint32_t off = 6; off < ANCHOR_SPACING; ++off) {
                assert(anchor_rgb(lane, start + off) == 0);
            }
        }
    }
    puts("Stationary anchors: PASS (both lanes, all 18 groups)");
}
