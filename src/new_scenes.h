#ifndef NEW_SCENES_H
#define NEW_SCENES_H
#include <stdint.h>
#include <stdbool.h>
/* All spatial inputs are from the measured camera map or shared zigzag path. */
static inline unsigned scene_abs(int v) { return v<0 ? (unsigned)-v : (unsigned)v; }
static inline unsigned scene_peak(int distance, unsigned width)
{
    unsigned d=scene_abs(distance);
    if(d>=width) return 0;
    unsigned v=(width-d)*255u/width;
    return v*v/255u;
}
static inline unsigned scene_angle_distance(unsigned a,unsigned b)
{
    unsigned d=(a-b)&255u;
    return d>128u ? 256u-d : d;
}
static inline uint32_t new_scene(char mode, bool ring, unsigned angle, unsigned radius,
                               unsigned path, unsigned x, unsigned y, uint32_t time)
{
    unsigned cyan=0,rose=0,warm=0;
    if(mode=='l') { /* Lightning travels along zigzag, then spreads over the arcs. */
        unsigned t=time%2400u;
        if(!ring && path!=65535u && t<1100u)
            cyan=scene_peak((int)(t*1024u/850u)-(int)path,125u);
        if(ring && t>=850u && t<1900u)
            cyan=scene_peak((int)scene_angle_distance(angle,64u)-(int)((t-850u)*128u/800u),18u);
    } else if(mode=='b') { /* Pendulum on the circle, with a matching path response. */
        unsigned t=time%2800u;
        unsigned triangle=t<1400u ? t : 2800u-t;
        unsigned position=triangle*255u/1400u;
        if(ring) cyan=scene_peak((int)scene_angle_distance(angle,position),22u);
        else if(path!=65535u) rose=scene_peak((int)path-(int)(position*1024u/255u),130u);
    } else if(mode=='c') { /* Opposing pulses collide, then release a circular wave. */
        unsigned t=time%2600u;
        if(!ring && path!=65535u && t<1100u) {
            unsigned travel=t*512u/950u;
            cyan=scene_peak((int)path-(int)travel,125u);
            rose=scene_peak((int)path-(int)(1024u-travel),125u);
        }
        if(ring && t>=950u && t<2150u)
            warm=scene_peak((int)scene_angle_distance(angle,128u)-(int)((t-950u)*128u/900u),20u);
    } else if(mode=='z') { /* Dark eclipsing wedge with bright coloured edges. */
        unsigned head=(time/9u)&255u;
        unsigned distance=scene_angle_distance(angle,head);
        if(ring) {
            cyan=scene_peak((int)distance-37,8u);
            rose=scene_peak((int)distance-56,10u);
            if(distance>56u) cyan+=32u;
        } else if(path!=65535u) {
            unsigned d=scene_angle_distance(path*255u/1024u,head);
            rose=scene_peak((int)d-45,12u);
        }
    } else if(mode=='r') { /* Falling drops, followed by ripples along the bottom arcs. */
        for(unsigned drop=0;drop<3u;++drop) {
            uint32_t shifted=time+drop*913u;
            unsigned t=shifted%2700u;
            unsigned seed=shifted/2700u+drop*17u;
            unsigned column=30u+(seed*73u+drop*49u)%195u;
            if(t<1900u) {
                unsigned row=t*255u/1900u;
                unsigned spot=scene_peak((int)x-(int)column,18u)*scene_peak((int)y-(int)row,25u)/255u;
                cyan+=spot;
            } else if(ring && y>160u) {
                unsigned distance=scene_angle_distance(angle,128u);
                cyan+=scene_peak((int)distance-(int)((t-1900u)*75u/650u),13u);
            }
        }
    } else if(mode=='h') { /* A core pulse expands along the folded path and into the rim. */
        unsigned t=time%1800u;
        if(!ring && path!=65535u)
            rose=scene_peak((int)(scene_abs((int)path-512)*2u)-(int)(t*1024u/1150u),140u);
        if(ring && t>=500u)
            cyan=scene_peak((int)radius-(int)((t-500u)*180u/1000u),19u);
    }
    unsigned red=rose*27u/255u+warm*30u/255u;
    unsigned green=cyan*22u/255u+warm*16u/255u;
    unsigned blue=cyan*32u/255u+rose*22u/255u;
    if(red>36u) red=36u;
    if(green>36u) green=36u;
    if(blue>36u) blue=36u;
    return (red<<16)|(green<<8)|blue;
}
#endif
