#ifndef ANIMATION_H
#define ANIMATION_H

#include "topology.h"

#define ANIMATION_STEP_MS 150u

static inline uint32_t animation_color(uint16_t route_index)
{
    /* A distinct colour on each next measured surface, including loop wrap. */
    static const uint32_t palette[] = {
        0xa00000u, 0x00a000u, 0x0000a0u,
        0xa08000u, 0xa00080u, 0x00a0a0u,
    };
    return palette[route_surface[route_index] % 6u];
}

static inline uint32_t animation_dim(uint32_t color)
{
    return (((color >> 16) & 255u) / 6u << 16) |
           (((color >> 8) & 255u) / 6u << 8) | ((color & 255u) / 6u);
}

static inline uint16_t animation_index(uint16_t route_index)
{
    return route_index < RED_LED_COUNT ? route_index
           : ROUTE_LED_COUNT - 1u - route_index;
}

static inline uint8_t animation_lane(uint16_t route_index)
{
    return route_index < RED_LED_COUNT ? 0u : 1u;
}

#endif
