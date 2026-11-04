#include <assert.h>
#include <stdio.h>
#include "tempo.h"
int main(void)
{
    tempo_t t={0};
    for(unsigned i=0;i<12;i++) tempo_hit(&t,i*500u);
    assert(tempo_bpm(&t,5500)==120);
    tempo_hit(&t,5550); /* duplicate transient */
    assert(t.last==5500);
    assert(tempo_bpm(&t,10000)==0);
    t=(tempo_t){0};
    for(unsigned i=0;i<12;i++) tempo_hit(&t,i*750u);
    assert(tempo_bpm(&t,8250)==80);
    t=(tempo_t){0};
    for(unsigned i=0;i<16;i++) tempo_hit(&t,i*400u+(i%3)*5u);
    assert(tempo_bpm(&t,6010)>=148 && tempo_bpm(&t,6010)<=152);
    t=(tempo_t){0};
    uint32_t now=0;
    const unsigned irregular[]={340,920,510,760,400,610,990};
    for(unsigned i=0;i<35;i++) { now+=irregular[i%7]; tempo_hit(&t,now); }
    assert(tempo_bpm(&t,now)==0);
    puts("Tempo: PASS (80/120/150 BPM, duplicate accents, silence)");
}
