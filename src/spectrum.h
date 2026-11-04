#ifndef SPECTRUM_H
#define SPECTRUM_H
#include <stdint.h>
/* Single-producer (audio IRQ), single-consumer (main loop) mailbox. */
volatile int16_t *spectrum_capture_begin(void);
void spectrum_capture_end(void);
void spectrum_process(void);
unsigned spectrum_band(unsigned band);
unsigned spectrum_dominant(void);
uint32_t spectrum_color(unsigned group);
#endif
