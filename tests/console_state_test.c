#include <assert.h>
#include <stdio.h>
#include "console_state.h"

int main(void)
{
    console_state_t state = {0, 0};
    assert(console_key(&state, '2', 288));
    assert(state.red == 1 && state.blue == 0);
    assert(console_key(&state, '4', 288));
    assert(state.red == 1 && state.blue == 1);
    assert(console_key(&state, '1', 288));
    assert(state.red == 0 && state.blue == 1);
    assert(console_key(&state, '3', 288));
    assert(state.red == 0 && state.blue == 0);
    for (unsigned i = 0; i < 1000; ++i) {
        console_key(&state, '1', 288);
        console_key(&state, '3', 288);
    }
    assert(state.red == 0 && state.blue == 0);
    for (unsigned i = 0; i < 1000; ++i) {
        console_key(&state, '2', 288);
        console_key(&state, '4', 288);
    }
    assert(state.red == 287 && state.blue == 287);
    assert(!console_key(&state, '\n', 288));
    assert(!console_key(&state, '?', 288));
    assert(state.red == 287 && state.blue == 287);
    assert(console_key(&state, '0', 288));
    assert(state.red == 0 && state.blue == 0);
    puts("Console keys: PASS (independent lanes, bounds, reset, no newline needed)");
}
