#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "ws2812_parallel.h"

static uint32_t decode(const uint16_t masks[24][2], unsigned lane)
{
    uint32_t value = 0;
    for (unsigned bit = 0; bit < 24; ++bit) {
        value = (value << 1) | (masks[bit][1u - lane] == WS2812_ONE_TICKS);
        assert(masks[bit][1u - lane] == WS2812_ZERO_TICKS ||
               masks[bit][1u - lane] == WS2812_ONE_TICKS);
    }
    return value;
}

int main(void)
{
    struct {
        uint32_t before;
        uint16_t masks[24][2];
        uint32_t after;
    } data = {.before = 0x12345678, .after = 0xabcdef01};
    for (unsigned value = 0; value < 256; ++value) {
        uint8_t r = value, g = value ^ 0x55u, b = value ^ 0xaau;
        uint32_t grb = ((uint32_t)g << 16) | ((uint32_t)r << 8) | b;
        for (unsigned first = 0; first < 2; ++first) {
            ws2812_encode(data.masks, first, r, g, b);
            ws2812_encode(data.masks, 1u - first, ~r, ~g, ~b);
            assert(decode(data.masks, first) == grb);
            assert(decode(data.masks, 1u - first) == (grb ^ 0xffffffu));
            ws2812_encode(data.masks, first, 0, 0, 0);
            assert(decode(data.masks, first) == 0);
            assert(decode(data.masks, 1u - first) == (grb ^ 0xffffffu));
            ws2812_encode(data.masks, first, 255, 255, 255);
            assert(decode(data.masks, first) == 0xffffffu);
            assert(decode(data.masks, 1u - first) == (grb ^ 0xffffffu));
            assert(data.before == 0x12345678);
            assert(data.after == 0xabcdef01);
        }
    }
    puts("Parallel GRB encoding: PASS (both lanes and update orders)");
}
