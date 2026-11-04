#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "spectrum.h"
static void tone(unsigned bin, unsigned expected)
{
    for(unsigned frame=0;frame<32;++frame) {
        volatile int16_t *samples=spectrum_capture_begin();assert(samples);
        for(unsigned i=0;i<256;++i) samples[i]=(int16_t)(12000*sin(6.283185307179586*bin*i/256));
        spectrum_capture_end();
        assert(!spectrum_capture_begin());
        spectrum_process();
    }
    assert(spectrum_dominant()==expected);
    assert(spectrum_band(expected)>150);
    assert(spectrum_color(0)!=0);
}
int main(void)
{
    tone(1,0);tone(3,1);tone(6,2);tone(12,3);tone(24,4);tone(48,5);tone(80,6);tone(112,7);
    for(unsigned frame=0;frame<100;++frame) {
        volatile int16_t *samples=spectrum_capture_begin();
        for(unsigned i=0;i<256;++i) samples[i]=321; /* DC is not music */
        spectrum_capture_end();spectrum_process();
    }
    for(unsigned i=0;i<8;++i) assert(spectrum_band(i)==0);
    puts("Spectrum: PASS (all eight bands, DC rejection, mailbox)");
}
