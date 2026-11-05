#ifndef MODE_CONTROLS_H
#define MODE_CONTROLS_H
#include <stdint.h>
#include <stdbool.h>
#define MODE_COUNT 13u
static const char animation_modes[MODE_COUNT]={'m','s','f','w','a','p','n','l','b','c','z','r','h'};
static inline bool animation_mode_valid(int key)
{
    for(unsigned i=0;i<MODE_COUNT;++i) if(key==animation_modes[i]) return true;
    return false;
}
static inline int animation_mode_command(char current, int key)
{
    if(key>='1' && key<='9') return animation_modes[key-'1'];
    if(key=='0') return animation_modes[9];
    if(key=='+' || key=='-') {
        unsigned i=0;
        while(i<MODE_COUNT && animation_modes[i]!=current) ++i;
        if(i==MODE_COUNT) i=0;
        return animation_modes[(i+(key=='+' ? 1u : MODE_COUNT-1u))%MODE_COUNT];
    }
    return key;
}
typedef struct { bool initialized, raw, stable; uint32_t changed; } mode_button_t;
static inline bool mode_button_press(mode_button_t *b, bool pressed, uint32_t now)
{
    if(!b->initialized) { b->initialized=true;b->raw=b->stable=pressed;b->changed=now;return false; }
    if(pressed!=b->raw) { b->raw=pressed;b->changed=now; }
    if(b->stable!=b->raw && now-b->changed>=30u) { b->stable=b->raw;return b->stable; }
    return false;
}
#endif
