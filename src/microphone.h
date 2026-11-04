#ifndef MICROPHONE_H
#define MICROPHONE_H
#include <stdint.h>
void microphone_init(void);
void microphone_update(void);
uint32_t microphone_level(void);
uint32_t microphone_raw(void);
uint32_t microphone_edge(void);
uint32_t microphone_blocks(void);
#endif
