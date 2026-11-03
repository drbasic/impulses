#ifndef CONSOLE_STATE_H
#define CONSOLE_STATE_H

#include <stdint.h>

typedef struct {
    uint16_t red;
    uint16_t blue;
} console_state_t;

/* No wrap: an accidental extra key must not jump to the other strip end. */
static inline int console_key(console_state_t *state, char key, uint16_t count)
{
    switch (key) {
    case '1': if (state->red > 0) --state->red; return 1;
    case '2': if (state->red + 1u < count) ++state->red; return 1;
    case '3': if (state->blue > 0) --state->blue; return 1;
    case '4': if (state->blue + 1u < count) ++state->blue; return 1;
    case '0': state->red = 0; state->blue = 0; return 1;
    default: return 0;
    }
}

#endif
