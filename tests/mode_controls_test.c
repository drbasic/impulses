#include <assert.h>
#include <stdio.h>
#include "mode_controls.h"
int main(void)
{
    mode_button_t b={0};
    assert(!mode_button_press(&b,false,0));
    assert(!mode_button_press(&b,true,10));
    assert(!mode_button_press(&b,false,15));
    assert(!mode_button_press(&b,true,20));
    assert(!mode_button_press(&b,true,49));
    assert(mode_button_press(&b,true,50));
    assert(!mode_button_press(&b,true,2000));
    assert(!mode_button_press(&b,false,2001));
    assert(!mode_button_press(&b,false,2031));
    assert(!mode_button_press(&b,true,2040));
    assert(mode_button_press(&b,true,2070));
    for(unsigned i=0;i<MODE_COUNT;++i) {
        if(i<9u) assert(animation_mode_command('m','1'+i)==animation_modes[i]);
        assert(animation_mode_valid(animation_modes[i]));
    }
    assert(!animation_mode_valid('e'));
    assert(!animation_mode_valid('8'));
    assert(animation_mode_command('h','+')=='m');
    assert(animation_mode_command('m','-')=='h');
    assert(animation_mode_command('m','0')=='c');
    puts("Controls: PASS (debounce, held button, selection and wrap)");
}
