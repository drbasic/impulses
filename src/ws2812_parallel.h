#ifndef WS2812_PARALLEL_H
#define WS2812_PARALLEL_H

#include <stdint.h>

#define WS2812_PINS ((1u << 7) | (1u << 6))
#define WS2812_ZERO_TICKS 24u /* 375 ns at 64 MHz. */
#define WS2812_ONE_TICKS 48u  /* 750 ns at 64 MHz. */

/* DMA burst order: CCR1=A6 (lane 1), CCR2=A7 (lane 0).
 * Keep the other output's PWM duty unchanged while encoding one lane.
 */
static inline void ws2812_encode(uint16_t samples[24][2], uint32_t lane,
                                 uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t channel = 1u - lane;
    uint32_t grb = ((uint32_t)g << 16) | ((uint32_t)r << 8) | b;
    for (uint32_t bit = 0; bit < 24u; ++bit) {
        samples[bit][channel] = (grb & 0x800000u) ? WS2812_ONE_TICKS
                                                       : WS2812_ZERO_TICKS;
        grb <<= 1;
    }
}

#endif
