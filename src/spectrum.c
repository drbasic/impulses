#include <stdint.h>
#include "spectrum.h"
#include "spectrum_tables.h"
static volatile int16_t mailbox[256];
static volatile unsigned ready;
static int16_t real[256], imag[256];
static unsigned bands[8], reference=4;
volatile int16_t *spectrum_capture_begin(void) { return ready ? 0 : mailbox; }
void spectrum_capture_end(void) { ready=1; }
static unsigned absolute(int value) { return value<0 ? (unsigned)-value : (unsigned)value; }
void spectrum_process(void)
{
    if (!ready) return;
    /* Copy before releasing the mailbox; audio IRQ never writes a ready frame. */
    for (unsigned i=0;i<256;++i) { real[i]=mailbox[i]; imag[i]=0; }
    ready=0;
    int32_t mean=0;
    for (unsigned i=0;i<256;++i) mean+=real[i];
    mean/=256;
    for (unsigned i=0;i<256;++i)
        real[i]=(int16_t)(((int32_t)real[i]-mean)*fft_window[i]/32768);
    for (unsigned i=1,j=0;i<256;++i) {
        unsigned bit=128;
        while (j&bit) { j^=bit; bit>>=1; }
        j^=bit;
        if (i<j) { int16_t tmp=real[i];real[i]=real[j];real[j]=tmp; }
    }
    /* Radix-2 FFT, Q15 twiddles, divide by 2 at each stage to avoid overflow. */
    for (unsigned size=2;size<=256;size*=2) {
        unsigned half=size/2, step=256/size;
        for (unsigned base=0;base<256;base+=size) {
            for (unsigned j=0;j<half;++j) {
                unsigned k=j*step;
                int32_t wr=fft_sin[(k+64)&255], wi=-fft_sin[k];
                unsigned a=base+j,b=a+half;
                int32_t tr=(wr*real[b]-wi*imag[b])/32768;
                int32_t ti=(wr*imag[b]+wi*real[b])/32768;
                int32_t ar=real[a],ai=imag[a];
                real[a]=(int16_t)((ar+tr)/2);imag[a]=(int16_t)((ai+ti)/2);
                real[b]=(int16_t)((ar-tr)/2);imag[b]=(int16_t)((ai-ti)/2);
            }
        }
    }
    /* fs=16129 Hz, bin spacing=63 Hz; approximate log-spaced bands. */
    static const unsigned ends[8]={2,4,8,16,32,64,96,129};
    unsigned start=1, energies[8],peak=0;
    for (unsigned b=0;b<8;++b) {
        unsigned maximum=0;
        for (unsigned i=start;i<ends[b];++i) {
            unsigned magnitude=absolute(real[i])+absolute(imag[i]);
            if (magnitude>maximum) maximum=magnitude;
        }
        energies[b]=maximum;
        if (maximum>peak) peak=maximum;
        start=ends[b];
    }
    if (peak>reference) reference=peak;
    else if (reference>4) reference-=(reference-4)/100+1;
    for (unsigned b=0;b<8;++b) {
        unsigned target=energies[b]>2 ? (energies[b]-2)*255/reference : 0;
        if (target>255) target=255;
        bands[b]=target>bands[b] ? (bands[b]+target*3)/4 : (bands[b]*7+target)/8;
    }
}
unsigned spectrum_band(unsigned band) { return band<8 ? bands[band] : 0; }
unsigned spectrum_dominant(void)
{
    unsigned best=0;
    for(unsigned i=1;i<8;++i) if(bands[i]>bands[best]) best=i;
    return best;
}
uint32_t spectrum_color(unsigned group)
{
    static const uint8_t colors[8][3]={{32,0,0},{32,9,0},{28,25,0},{0,32,0},
                                     {0,26,28},{0,3,32},{18,0,32},{32,0,15}};
    static unsigned chosen[3]={0,0,4};
    if(group>2) group=0;
    unsigned first=group==2 ? 4 : 0, end=group==1 ? 4 : 8;
    unsigned best=first;
    for(unsigned i=first+1;i<end;++i) if(bands[i]>bands[best]) best=i;
    /* Hold the current colour through small spectral fluctuations. */
    unsigned selected=chosen[group];
    if(selected<first || selected>=end || bands[best]>bands[selected]+12u) selected=best;
    chosen[group]=selected;
    unsigned strength=bands[selected];
    return ((colors[selected][0]*strength/255u)<<16) |
           ((colors[selected][1]*strength/255u)<<8) | (colors[selected][2]*strength/255u);
}
