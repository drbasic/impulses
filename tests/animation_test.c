#include <assert.h>
#include <stdio.h>
#include "animation.h"

int main(void)
{
    unsigned seen[2][254] = {{0}};
    assert(ANIMATION_STEP_MS == 150);
    for (uint16_t p = 0; p < ROUTE_LED_COUNT; ++p) {
        unsigned lane = animation_lane(p), index = animation_index(p);
        assert(lane < 2 && index < (lane ? BLUE_LED_COUNT : RED_LED_COUNT));
        assert(++seen[lane][index] == 1);
        assert(route_surface[p] < SURFACE_COUNT);
        uint32_t color = animation_color(p), dim = animation_dim(color);
        assert(color != 0 && dim != 0);
        for (unsigned shift = 0; shift < 24; shift += 8) {
            assert(((dim >> shift) & 255) <= ((color >> shift) & 255) / 6);
        }
        uint16_t target = route_reflection[p];
        assert(target == NO_REFLECTION || (target < ROUTE_LED_COUNT && target != p));
        uint16_t next = (p + 1u) % ROUTE_LED_COUNT;
        if (route_surface[p] != route_surface[next]) {
            assert(animation_color(p) != animation_color(next));
        }
    }
    assert(animation_lane(158) == 0 && animation_index(158) == 158);
    assert(animation_lane(159) == 1 && animation_index(159) == 253);
    assert(animation_lane(412) == 1 && animation_index(412) == 0);
    puts("Animation: PASS (413 pixels exactly once, all surface transitions, dim reflections)");
}
