#ifndef AUDIO_FILTER_H
#define AUDIO_FILTER_H
#include <stdint.h>
#include <stdbool.h>
typedef struct { int32_t dc_q8; bool initialized; } audio_dc_filter_t;
static inline int32_t audio_dc_filter(audio_dc_filter_t *filter, int16_t sample)
{
    int32_t target=(int32_t)sample*256;
    if (!filter->initialized) { filter->dc_q8=target; filter->initialized=true; }
    filter->dc_q8+=(target-filter->dc_q8)/256;
    return (int32_t)sample-filter->dc_q8/256;
}
#endif
