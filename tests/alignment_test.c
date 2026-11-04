#include <assert.h>
#include <stdio.h>
#include "alignment.h"

int main(void)
{
    assert(alignment_move(0, -1) == ROUTE_LED_COUNT - 1);
    assert(alignment_move(ROUTE_LED_COUNT - 1, 1) == 0);
    for (unsigned p = 0; p < ROUTE_LED_COUNT; ++p) {
        unsigned guess = alignment_guess(p);
        assert(guess < ROUTE_LED_COUNT && guess != p);
        unsigned next = alignment_next_surface(p);
        assert(next < ROUTE_LED_COUNT && route_surface[next] != route_surface[p]);
        for (unsigned i = 0; i < ALIGNMENT_CANDIDATES; ++i) {
            unsigned target = alignment_candidate(p, i);
            assert(target < ROUTE_LED_COUNT);
            assert(alignment_move(target, 2 - (int)i) == p);
            for (unsigned j = 0; j < i; ++j) {
                assert(alignment_candidate(p, j) != target);
                assert(alignment_color(i) != alignment_color(j));
            }
        }
    }
    puts("Alignment: PASS (route wrap, guesses, surfaces, five distinct candidates)");
}
