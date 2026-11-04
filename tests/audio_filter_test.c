#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "audio_filter.h"
#include "audio_gate.h"
int main(void)
{
    audio_dc_filter_t f={0};
    for(unsigned i=0;i<10000;++i) assert(audio_dc_filter(&f,500)==0);
    int32_t value=0;
    for(unsigned i=0;i<20000;++i) value=audio_dc_filter(&f,1700);
    assert(value>=-1 && value<=1);
    unsigned total=0;
    for(unsigned i=0;i<16000;++i) {
        value=audio_dc_filter(&f,(int16_t)(1700+1000*sin(6.283185307179586*500*i/16000)));
        total+=value<0 ? -value : value;
    }
    assert(total/16000>580 && total/16000<700);
    for(unsigned i=0;i<10000;++i) audio_dc_filter(&f,i%2 ? 32767 : -32768);
    audio_gate_t gate={0};
    audio_gate_update(&gate,100,220,5,200); /* old biased background must not open */
    assert(!audio_gate_open(&gate,100));
    audio_gate_update(&gate,200,40,35,80); /* music without any tempo estimate */
    assert(audio_gate_open(&gate,200));
    assert(audio_gate_open(&gate,800));
    assert(!audio_gate_open(&gate,900));
    puts("Audio: PASS (DC removal, sine preservation, extremes, background/music gate without BPM)");
}
