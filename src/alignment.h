#ifndef ALIGNMENT_H
#define ALIGNMENT_H

#include "animation.h"

#define ALIGNMENT_CANDIDATES 5u

/* Positions follow the whole physical route, so opposite sides may belong
 * to the same electrical strip. The old reflection map is only a starting guess. */
static inline uint16_t alignment_move(uint16_t position, int delta)
{
    return (uint16_t)((position + ROUTE_LED_COUNT + delta) % ROUTE_LED_COUNT);
}

static inline uint16_t alignment_candidate(uint16_t center, unsigned candidate)
{
    return alignment_move(center, (int)candidate - 2);
}

static inline uint16_t alignment_guess(uint16_t white)
{
    uint16_t guess = route_reflection[white];
    return guess == NO_REFLECTION ? alignment_move(white, ROUTE_LED_COUNT / 2) : guess;
}

static inline uint16_t alignment_next_surface(uint16_t white)
{
    uint16_t next = white;
    do {
        next = alignment_move(next, 1);
    } while (route_surface[next] == route_surface[white] && next != white);
    return next;
}

static inline uint32_t alignment_color(unsigned candidate)
{
    static const uint32_t colors[ALIGNMENT_CANDIDATES] = {
        0x800000u, 0x806000u, 0x008000u, 0x008080u, 0x000080u
    };
    return colors[candidate];
}

#endif
