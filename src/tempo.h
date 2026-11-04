#ifndef TEMPO_H
#define TEMPO_H
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    uint32_t last, period, locked_at;
    uint16_t intervals[7];
    unsigned count, next, confidence;
    bool have_last;
} tempo_t;
static inline void tempo_hit(tempo_t *t, uint32_t now)
{
    if (!t->have_last) { t->last=now; t->have_last=true; return; }
    uint32_t delta=now-t->last;
    if (delta<260u) return; /* reject repeated edges of the same accent */
    t->last=now;
    if (delta>2200u) { t->count=t->next=t->confidence=0; t->period=0; return; }
    while (delta>1000u) delta=(delta+1u)/2u;
    while (delta<333u) delta*=2u;
    t->intervals[t->next]=(uint16_t)delta;
    t->next=(t->next+1u)%7u;
    if (t->count<7u) ++t->count;
    if (t->count<5u) return;
    uint16_t sorted[7];
    for (unsigned i=0;i<t->count;++i) {
        unsigned j=i; uint16_t value=t->intervals[i];
        while (j && sorted[j-1]>value) { sorted[j]=sorted[j-1]; --j; }
        sorted[j]=value;
    }
    uint32_t median=sorted[t->count/2u];
    unsigned agree=0;
    for (unsigned i=0;i<t->count;++i)
        if ((uint32_t)sorted[i]*100u>=median*88u && (uint32_t)sorted[i]*100u<=median*112u) ++agree;
    t->confidence=agree*100u/t->count;
    if (agree*5u>=t->count*4u) {
        t->period=t->period ? (t->period*3u+median)/4u : median;
        t->locked_at=now;
    }
}
static inline unsigned tempo_bpm(const tempo_t *t, uint32_t now)
{
    return t->period && now-t->last<3000u && now-t->locked_at<3000u ? 60000u/t->period : 0u;
}
#endif
