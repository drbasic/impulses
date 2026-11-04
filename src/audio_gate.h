#ifndef AUDIO_GATE_H
#define AUDIO_GATE_H
#include <stdint.h>
#include <stdbool.h>
typedef struct { uint32_t last_signal; bool detected; } audio_gate_t;
static inline void audio_gate_update(audio_gate_t *gate, uint32_t now,
                                     unsigned amplitude, unsigned edge, unsigned spectral_peak)
{
    /* Measured background EDGE <=11, music EDGE >=35. The amplitude is now
     * DC-corrected; do not compare against the old biased RAW measurements. */
    if (amplitude>6u && edge>18u && spectral_peak>12u) {
        gate->last_signal=now; gate->detected=true;
    }
}
static inline bool audio_gate_open(const audio_gate_t *gate, uint32_t now)
{
    return gate->detected && now-gate->last_signal<700u;
}
#endif
