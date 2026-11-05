#include <stdint.h>
#include "stm32g0xx.h"
#include "ws2812_parallel.h"
#include "animation.h"
#include "flame_geometry.h"
#include "zigzag_path.h"
#include "usb_console.h"
#include "microphone.h"
#include "tempo.h"
#include "spectrum.h"
#include "audio_gate.h"
#include "mode_controls.h"
#include "new_scenes.h"
#include <stdio.h>

#define LED_COUNT BLUE_LED_COUNT
#define FRAME_BITS (LED_COUNT * 24u)
#define RESET_SLOTS 322u
#define DMA_SAMPLES ((FRAME_BITS + RESET_SLOTS) * 2u)

_Static_assert(DMA_SAMPLES <= 65535u, "DMA transfer counter overflow");

/* Interleaved TIM3 CCR1 (A6), CCR2 (A7), followed by low reset slots.
 * DMA accesses TIM3 DMAR, never GPIO: G0 GPIO is on the CPU-only IOPORT bus.
 */
static uint16_t frame[FRAME_BITS + RESET_SLOTS][2];

static void delay_ms(uint32_t ms)
{
    while (ms-- != 0u) {
        SysTick->VAL = 0;
        (void)SysTick->CTRL; /* Clear a stale COUNTFLAG before waiting. */
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u) {
        }
    }
}

static void init(void)
{
    /* Start on HSI16 before configuring the 64 MHz PLL. */
    RCC->CR |= RCC_CR_HSION;
    while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {
    }
    RCC->CR &= ~RCC_CR_HSIDIV;
    RCC->CFGR &= ~(RCC_CFGR_SW | RCC_CFGR_HPRE | RCC_CFGR_PPRE);
    while ((RCC->CFGR & RCC_CFGR_SWS) != 0u) {
    }
    RCC->APBENR1 |= RCC_APBENR1_PWREN;
    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_VOS) | PWR_CR1_VOS_0;
    while ((PWR->SR2 & PWR_SR2_VOSF) != 0u) {
    }
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_1;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_1) {
    }
    RCC->CR &= ~RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) != 0u) {
    }
    /* HSI16 / 1 * 8 / 2 = 64 MHz; PLLR divisor encoding is divisor - 1. */
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI |
                   (8u << RCC_PLLCFGR_PLLN_Pos) |
                   RCC_PLLCFGR_PLLR_0 | RCC_PLLCFGR_PLLREN;
    RCC->CR |= RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) == 0u) {
    }
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_1;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLLRCLK) {
    }
    SystemCoreClock = 64000000u;
    SysTick->LOAD = 64000u - 1u;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
    RCC->AHBENR |= RCC_AHBENR_DMA1EN; /* Also clocks DMAMUX. */
    RCC->APBENR1 |= RCC_APBENR1_TIM3EN;
    (void)RCC->APBENR1;
    GPIOA->BSRR = WS2812_PINS << 16;
    GPIOA->MODER = (GPIOA->MODER & ~((3u << 14) | (3u << 12))) |
                   (1u << 14) | (1u << 12);
    GPIOA->OTYPER &= ~WS2812_PINS;
    GPIOA->OSPEEDR |= (3u << 14) | (3u << 12);
    GPIOA->PUPDR &= ~((3u << 14) | (3u << 12));
    /* AF1: A6=TIM3_CH1, A7=TIM3_CH2. */
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((15u << 24) | (15u << 28))) |
                    (1u << 24) | (1u << 28);

    TIM3->CR1 = 0;
    TIM3->DIER = 0;
    TIM3->CR2 = 0;
    TIM3->PSC = 0;
    TIM3->ARR = 79u; /* 80 / 64 MHz = 1.25 us per WS2812 bit. */
    TIM3->CCMR1 = (6u << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE |
                   (6u << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
    TIM3->CCER = 0;
    TIM3->CCR1 = 0;
    TIM3->CCR2 = 0;
    /* DMA burst starts at CCR1 (offset 0x34 / 4), two registers per update. */
    TIM3->DCR = 13u | TIM_DCR_DBL_0;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->SR = 0;
    DMAMUX1_Channel0->CCR = 37u; /* RM0444: TIM3_UP. */
}

static void encode(uint32_t lane, uint32_t led, uint8_t r, uint8_t g, uint8_t b)
{
    ws2812_encode(frame + led * 24u, lane, r, g, b);
}

static void show(void)
{
    TIM3->CR1 = 0;
    TIM3->DIER = 0;
    DMA1_Channel1->CCR = 0;
    TIM3->CCR1 = 0;
    TIM3->CCR2 = 0;
    TIM3->CNT = 0;
    TIM3->EGR = TIM_EGR_UG; /* Load low PWM before connecting AF outputs. */
    TIM3->SR = 0;
    DMA1->IFCR = DMA_IFCR_CGIF1;
    DMA1_Channel1->CPAR = (uint32_t)&TIM3->DMAR;
    DMA1_Channel1->CMAR = (uint32_t)frame;
    DMA1_Channel1->CNDTR = DMA_SAMPLES;
    DMA1_Channel1->CCR = DMA_CCR_DIR | DMA_CCR_PSIZE_0 | DMA_CCR_MSIZE_0 |
                         DMA_CCR_PL | DMA_CCR_MINC | DMA_CCR_EN;
    __DMB();
    TIM3->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E;
    GPIOA->MODER = (GPIOA->MODER & ~((3u << 14) | (3u << 12))) |
                   (2u << 14) | (2u << 12);
    TIM3->DIER = TIM_DIER_UDE;
    TIM3->CR1 = TIM_CR1_CEN;
    uint32_t status;
    do {
        status = DMA1->ISR;
    } while ((status & (DMA_ISR_TCIF1 | DMA_ISR_TEIF1)) == 0u);
    /* Trailing zero-duty slots have already held both outputs low >400 us. */
    TIM3->CR1 = 0;
    TIM3->DIER = 0;
    DMA1_Channel1->CCR = 0;
    GPIOA->BSRR = WS2812_PINS << 16;
    GPIOA->MODER = (GPIOA->MODER & ~((3u << 14) | (3u << 12))) |
                   (1u << 14) | (1u << 12);
    TIM3->CCER = 0;
    if ((status & DMA_ISR_TEIF1) != 0u) {
        for (;;) {
            __WFI();
        }
    }
}

static void encode_route(uint16_t position, uint32_t rgb)
{
    encode(animation_lane(position), animation_index(position),
           (uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb);
}

/* Angle in screen coordinates: top=0, right=64, bottom=128, left=192.
 * Subtracting time rotates the arms clockwise. */
static uint8_t vortex_angle(int x, int y)
{
    unsigned ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    unsigned sum = ax + ay;
    if (!sum) return 0;
    unsigned part = ax * 64u / sum;
    if (y < 0) return x >= 0 ? part : 256u - part;
    return x >= 0 ? 128u - part : 128u + part;
}

static unsigned integer_sqrt(unsigned n)
{
    unsigned result = 0, bit = 1u << 14;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= result + bit) { n -= result + bit; result = (result >> 1) + bit; }
        else result >>= 1;
        bit >>= 2;
    }
    return result;
}

static unsigned fire_wave(uint32_t phase)
{
    unsigned p = phase & 255u;
    return p < 128u ? p * 2u : (255u - p) * 2u;
}

/* A smooth pseudo-random field shared by both surfaces of the figure. */
static unsigned fire_hash(uint32_t x, uint32_t y)
{
    uint32_t n = x * 0x8da6b343u ^ y * 0xd8163841u ^ 0xcb1ab31fu;
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return (n ^ (n >> 16)) & 255u;
}

static unsigned fire_noise(uint32_t x, uint32_t y)
{
    unsigned fx = x & 255u, fy = y & 255u;
    uint32_t ix = x >> 8, iy = y >> 8;
    unsigned a = fire_hash(ix, iy) * (256u - fx) + fire_hash(ix + 1u, iy) * fx;
    unsigned b = fire_hash(ix, iy + 1u) * (256u - fx) + fire_hash(ix + 1u, iy + 1u) * fx;
    return ((a * (256u - fy) + b * fy) >> 16);
}

static uint32_t fire_audio_start;
static unsigned fire_audio_power, fire_previous_loud;

static uint32_t fire_color(unsigned x, unsigned y, uint32_t elapsed)
{
    /* Camera coordinates grow downward: increasing the sampled field's y
     * moves the pattern up. Two non-repeating scales give changing tongues. */
    uint32_t rise = elapsed / 16u;
    unsigned large = fire_noise(x * 9u, y * 8u + rise * 8u);
    unsigned detail = fire_noise(x * 19u + 517u, y * 15u + rise * 13u + 931u);
    unsigned heat = (large * 3u + detail) / 4u;
    heat = heat > 70u ? (heat - 70u) * 255u / 185u : 0u;
    heat = heat * (130u + y / 2u) / 257u;
    unsigned embers = y > 200u ? (y - 200u) * 48u / 55u : 0u;
    if (embers > heat) heat = embers;
    uint32_t age=elapsed-fire_audio_start;
    unsigned burst=0;
    if(fire_audio_power && age<1700u) {
        int center_y=245-(int)(age*230u/1500u);
        unsigned center_x=30u+fire_hash(fire_audio_start/100u,7u)%195u;
        int dx=(int)x-(int)center_x,dy=(int)y-center_y;
        if(dx<0) dx=-dx;
        if(dy<0) dy=-dy;
        if(dx<42 && dy<65) {
            burst=(42u-(unsigned)dx)*(65u-(unsigned)dy)*fire_audio_power/(42u*65u);
            if(burst>heat) heat=burst;
        }
    }
    unsigned red = heat * 36u / 255u+burst*16u/255u;
    unsigned green = (heat > 70u ? (heat - 70u) * 16u / 185u : 0u)+burst*9u/255u;
    unsigned blue = heat > 220u ? (heat - 220u) * 2u / 35u : 0u;
    return (red << 16) | (green << 8) | blue;
}

/* Arc ranges follow the measured global contour. Junction pixels are grouped
 * with the adjacent arc so the gaps stay visible. */
static bool circle_part(uint16_t p)
{
    return p <= 23u || (p >= 129u && p <= 230u) || p >= 339u;
}
static bool inner_circle(uint16_t p)
{
    return (p >= 129u && p <= 176u) || (p >= 339u && p <= 385u);
}
static uint32_t linked_color(uint16_t p, int x, int y, uint32_t elapsed)
{
    unsigned tick = elapsed / 14u;
    unsigned phase;
    if (circle_part(p)) {
        phase = (uint8_t)(vortex_angle(x, y) - tick);
        /* Slowly travel between matched and offset inner/outer colours. */
        if (inner_circle(p)) phase = (uint8_t)(phase + fire_wave(elapsed / 140u) / 4u);
    } else {
        /* Increasing x moves the same wave left to right across the zigzag. */
        phase = (uint8_t)((unsigned)(x + 128) - tick);
    }
    /* Two short, soft-edged flashes separated by unlit sections. */
    unsigned distance = phase & 127u;
    if (distance > 64u) distance = 128u - distance;
    if (distance >= 24u) return 0;
    unsigned pulse = (24u - distance) * 255u / 24u;
    pulse = pulse * pulse / 255u;
    unsigned r = pulse * 28u / 255u;
    unsigned g = pulse * 8u / 255u;
    unsigned b = pulse * 32u / 255u;
    return (r << 16) | (g << 8) | b;
}

typedef struct { uint32_t start; unsigned power; uint32_t color; unsigned travel; bool burst; } music_pulse_t;
static music_pulse_t music_pulses[4];
static unsigned music_next, music_envelope, music_loud;
static uint32_t music_spectrum[3];
static unsigned music_bass, music_mid, music_high, music_flux_average, music_previous_bands[8];
static unsigned music_kick;
static uint32_t music_spark_time;
typedef struct { uint32_t stamp, color; unsigned phase, envelope, bass; } music_frame_t;
static music_frame_t music_history[16], music_echo;
static unsigned music_history_next;

static uint32_t music_blend_color(uint32_t old, uint32_t target)
{
    unsigned r=(((old>>16)&255u)*3u+((target>>16)&255u))/4u;
    unsigned g=(((old>>8)&255u)*3u+((target>>8)&255u))/4u;
    unsigned b=((old&255u)*3u+(target&255u))/4u;
    return (r<<16)|(g<<8)|b;
}
static uint32_t music_last_hit, music_last_clap, music_time, music_phase;
static uint32_t music_raw_average, music_previous_raw, music_seen_block;
static unsigned music_speed = 16u;
static uint32_t music_onsets, music_claps;
static uint32_t music_mix, music_last_data;
static tempo_t music_tempo;
static audio_gate_t music_gate;

static void music_update(uint32_t elapsed, unsigned level)
{
    uint32_t dt=elapsed-music_time;
    music_time=elapsed;

    unsigned bpm=tempo_bpm(&music_tempo,elapsed);
    bool active=audio_gate_open(&music_gate,elapsed) && elapsed-music_last_data<300u;
    int32_t target=active ? 65535 : 0;
    if (dt>100u) dt=100u;
    int32_t difference=target-(int32_t)music_mix;
    int32_t change=difference*(int32_t)dt/(active ? 180 : 1800);
    if (!change && difference) change=difference>0 ? 1 : -1;
    music_mix=(uint32_t)((int32_t)music_mix+change);
    unsigned beat_speed=bpm ? bpm*256u/120u : 180u;
    unsigned target_speed=16u+(beat_speed-16u)*music_mix/65535u;
    music_speed=target_speed;
    music_phase += dt*(music_speed+music_kick/5u)*256u/1000u;
    music_kick=music_kick*15u/16u;
    music_envelope=(music_envelope*3u+level)/4u;
    uint32_t block=microphone_blocks();
    if (block==music_seen_block) return;
    music_seen_block=block;
    music_last_data=elapsed;
    unsigned raw=microphone_raw();
    unsigned edge=microphone_edge();
    unsigned low=0,mid=0,high=0,flux=0,high_flux=0,spectral_peak=0;
    for (unsigned i=0;i<8u;++i) {
        unsigned value=spectrum_band(i);
        if(value>spectral_peak) spectral_peak=value;
        unsigned rise=value>music_previous_bands[i] ? value-music_previous_bands[i] : 0u;
        flux+=rise;
        if(i>=5u) high_flux+=rise;
        music_previous_bands[i]=value;
        if(i<2u) low+=value;
        else if(i<5u) mid+=value;
        else high+=value;
    }
    audio_gate_update(&music_gate,elapsed,raw,edge,spectral_peak);
    music_bass=(music_bass*3u+low/2u)/4u;
    music_mid=(music_mid*3u+mid/3u)/4u;
    music_high=(music_high*3u+high/3u)/4u;
    music_spectrum[0]=music_blend_color(music_spectrum[0],spectrum_color(0));
    music_spectrum[1]=music_blend_color(music_spectrum[1],spectrum_color(1));
    music_spectrum[2]=music_blend_color(music_spectrum[2],spectrum_color(2));
    bool spectral_accent=flux>music_flux_average+55u && flux>80u;
    if(high_flux>80u && elapsed-music_spark_time>110u) music_spark_time=elapsed;
    music_flux_average=(music_flux_average*15u+flux)/16u;
    music_frame_t current={elapsed,music_spectrum[2],(music_phase>>8)&255u,music_envelope,music_bass};
    music_history[music_history_next]=current;
    music_history_next=(music_history_next+1u)%16u;
    music_echo=current;
    uint32_t best_age=0xffffffffu;
    for(unsigned i=0;i<16u;++i) {
        uint32_t age=elapsed-music_history[i].stamp;
        if(age>=120u && age<best_age) { best_age=age;music_echo=music_history[i]; }
    }
    if (!music_raw_average) music_raw_average=raw;
    /* Immediate loudness path: one microphone block, independent of BPM lock. */
    unsigned loud_threshold=music_raw_average+music_raw_average/2u+30u;
    unsigned loud=edge>18u && raw>loud_threshold ? (raw-loud_threshold)*255u/(music_raw_average*2u+64u) : 0u;
    if (loud>255u) loud=255u;
    if (loud>music_loud) music_loud=loud;
    else music_loud=music_loud*15u/16u;
    bool rising=raw>music_raw_average+music_raw_average/2u+20u &&
                raw>music_previous_raw+music_previous_raw/5u+4u;
    bool clap=rising && raw>music_raw_average*2u+20u && edge>raw &&
              elapsed-music_last_clap>300u;
    if ((rising || spectral_accent) && edge>18u && raw>10u && elapsed-music_last_hit>220u) {
        /* Isolated claps flash, but do not reset the estimated music tempo. */
        if (!clap) tempo_hit(&music_tempo,elapsed);
        music_pulses[music_next].start=elapsed;
        music_pulses[music_next].power=level>55u ? level : 55u;
        music_pulses[music_next].burst=clap;
        music_pulses[music_next].color=music_spectrum[0];
        unsigned detected_bpm=tempo_bpm(&music_tempo,elapsed);
        music_pulses[music_next].travel=detected_bpm ? 90000u/detected_bpm : 850u;
        music_kick=music_bass;
        music_next=(music_next+1u)%4u;
        music_last_hit=elapsed;
        ++music_onsets;
        if (clap) { music_last_clap=elapsed; ++music_claps; }
    }
    music_raw_average=(music_raw_average*31u+raw)/32u;
    music_previous_raw=raw;
}

static uint32_t sound_color(uint16_t p, int x, int y, uint32_t elapsed,
                            unsigned level, uint32_t pulse_start, unsigned pulse_power)
{
    (void)level; (void)pulse_start; (void)pulse_power;
    unsigned r = 0, g = 0, b = 0;
    if (!circle_part(p)) {
        uint16_t path = zigzag_progress[p];
        if (path == ZIGZAG_NONE) return 0;
        for (unsigned i = 0; i < 4u; ++i) {
            uint32_t age = elapsed - music_pulses[i].start;
            if (!music_pulses[i].power || age > 1500u) continue;
            unsigned travel=music_pulses[i].travel;
            if (travel>1600u) travel=1600u;
            int position=(int)path;
            if (music_pulses[i].burst) {
                position=position>512 ? (position-512)*2 : (512-position)*2;
                travel=650u;
            }
            int distance = (int)(age * 1024u / travel) - position;
            if (distance < -45 || distance > 220) continue;
            unsigned glow = distance < 0 ? (unsigned)(distance+45)*255u/45u
                                         : (unsigned)(220-distance)*255u/220u;
            glow = glow * glow / 255u;
            glow = glow * music_pulses[i].power / 255u;
            uint32_t color=music_pulses[i].color;
            r+=glow*((color>>16)&255u)/255u;
            g+=glow*((color>>8)&255u)/255u;
            b+=glow*(color&255u)/255u;
        }
    } else {
        bool inner=inner_circle(p);
        unsigned phase_head=inner ? music_echo.phase : ((music_phase>>8)&255u);
        unsigned envelope=inner ? music_echo.envelope : music_envelope;
        unsigned bass=inner ? music_echo.bass : music_bass;
        unsigned angle=vortex_angle(x,y);
        unsigned phase=(angle-phase_head)&255u;
        unsigned width=38u+bass*25u/255u;
        for(unsigned i=0;i<2u;++i) {
            unsigned tail=(phase+i*128u)&255u;
            if(tail>=width) continue;
            unsigned glow=(width-tail)*255u/width;
            glow=glow*glow/255u;
            glow=glow*(80u+envelope*175u/255u)/255u;
            uint32_t color=inner ? music_echo.color : music_spectrum[i ? 2 : 1];
            r+=glow*((color>>16)&255u)/255u;
            g+=glow*((color>>8)&255u)/255u;
            b+=glow*(color&255u)/255u;
        }
        uint32_t spark_age=elapsed-music_spark_time;
        if(music_spark_time && spark_age<150u) {
            unsigned region=angle/8u;
            unsigned hash=region*1103515245u+(music_spark_time/110u)*12345u;
            if((hash>>24)%9u==0u) {
                unsigned sparkle=(150u-spark_age)*music_high/150u;
                g+=sparkle*12u/255u;b+=sparkle*20u/255u;
            }
        }
        uint32_t clap_age=elapsed-music_last_clap;
        if (music_last_clap && clap_age<240u) {
            unsigned flash=(240u-clap_age)*14u/240u;
            r+=flash; g+=flash*3u/4u; b+=flash/2u;
        }
    }
    if (r>36u) r=36u;
    if (g>36u) g=36u;
    if (b>36u) b=36u;
    /* Quiet scene: a sparse, faint moving patch on an unlit background. The phase
     * follows physical arc angle or the shared longitudinal zigzag path. */
    unsigned idle_phase;
    if (circle_part(p)) idle_phase=(vortex_angle(x,y)-elapsed/80u)&255u;
    else {
        unsigned path=zigzag_progress[p];
        idle_phase=((path==ZIGZAG_NONE ? 0u : path*255u/1024u)-elapsed/80u)&255u;
    }
    unsigned idle_distance=idle_phase<128u ? idle_phase : 256u-idle_phase;
    unsigned wave=idle_distance<22u ? (22u-idle_distance)*255u/22u : 0u;
    wave=wave*wave/255u;
    unsigned idle_blue=wave*5u/255u;
    unsigned idle_green=wave*2u/255u;
    unsigned mix=music_mix>>8;
    /* An unmistakable isolated clap may still light up the circle briefly. */
    uint32_t clap_age=elapsed-music_last_clap;
    if (circle_part(p) && music_last_clap && clap_age<240u) {
        unsigned clap_mix=(240u-clap_age)*255u/240u;
        if (clap_mix>mix) mix=clap_mix;
    }
    r=r*mix/255u;
    g=(g*mix+idle_green*(255u-mix))/255u;
    b=(b*mix+idle_blue*(255u-mix))/255u;
    if (circle_part(p)) {
        uint32_t color=music_spectrum[0];
        r+=music_loud*((color>>16)&255u)/765u;
        g+=music_loud*((color>>8)&255u)/765u;
        b+=music_loud*(color&255u)/765u;
        if (r>36u) r=36u;
        if (g>36u) g=36u;
        if (b>36u) b=36u;
    }
    return (r<<16)|(g<<8)|b;
}

static uint32_t effect_clock, effect_fraction;
static unsigned effect_gain;
static char effect_render_mode;
static void encode_effect(uint16_t p, uint32_t color)
{
    if(effect_render_mode!='m' && effect_render_mode!='f') {
        unsigned r=((color>>16)&255u)*effect_gain/255u;
        unsigned g=((color>>8)&255u)*effect_gain/255u;
        unsigned b=(color&255u)*effect_gain/255u;
        color=(r<<16)|(g<<8)|b;
    }
    encode_route(p,color);
}

static void draw_animation(uint32_t elapsed, char mode, unsigned sound_level,
                           uint32_t pulse_start, unsigned pulse_power)
{
    effect_render_mode=mode;
    effect_gain=16u+(music_mix>>8)*128u/255u+music_loud/3u;
    if(effect_gain>255u) effect_gain=255u;
    if(mode!='m' && mode!='f') elapsed=effect_clock;
    for (uint32_t led = 0; led < LED_COUNT; ++led) {
        encode(0, led, 0, 0, 0);
        encode(1, led, 0, 0, 0);
    }
    for (uint16_t p = 0; p < ROUTE_LED_COUNT; ++p) {
        int x = (int)flame_xy[p][0] - 128;
        int y = (int)flame_xy[p][1] - 128;
        unsigned radius = integer_sqrt((unsigned)(x*x + y*y));
        unsigned glow;
        if (mode == 'm') {
            encode_effect(p, sound_color(p, x, y, elapsed, sound_level, pulse_start, pulse_power));

        } else if (mode == 's') {
            encode_effect(p, linked_color(p, x, y, elapsed));
        } else if (mode == 'f') {
            encode_effect(p, fire_color(flame_xy[p][0], flame_xy[p][1], elapsed));
        } else if (mode == 'a') {
            unsigned noise=fire_noise(flame_xy[p][0]*6u+elapsed/10u,
                                      flame_xy[p][1]*4u+elapsed/22u);
            unsigned light=noise>100u ? (noise-100u)*32u/155u : 0u;
            unsigned hue=fire_wave(flame_xy[p][0]+elapsed/70u);
            encode_effect(p, ((light*hue/300u)<<16) |
                         ((light*(255u-hue)/255u)<<8) | (light*3u/4u));
        } else if (mode == 'p') {
            unsigned head=(elapsed/18u)%210u;
            int delta=(int)radius-(int)head;
            if(delta<0) delta=-delta;
            unsigned light=delta<18 ? (18u-(unsigned)delta)*32u/18u : 0u;
            light=light*light/32u;
            unsigned hue=fire_wave(elapsed/80u);
            encode_effect(p, ((light*hue/255u)<<16) |
                         ((light*(255u-hue)/255u)<<8) | light);
        } else if (mode == 'n') {
            unsigned noise=fire_noise(flame_xy[p][0]*15u+elapsed/15u,
                                     flame_xy[p][1]*16u+elapsed/30u);
            unsigned light=noise>175u ? (noise-175u)*30u/80u : 0u;
            light=light*light/30u;
            encode_effect(p, ((light/2u)<<16)|((light/5u)<<8)|light);
        } else if (mode=='l' || mode=='b' || mode=='c' || mode=='z' || mode=='r' || mode=='h') {
            encode_effect(p,new_scene(mode,circle_part(p),vortex_angle(x,y),radius,
                                      zigzag_progress[p],flame_xy[p][0],flame_xy[p][1],elapsed));
        } else if (mode == 'w') {
            uint8_t phase = (uint8_t)(vortex_angle(x, y) - ((elapsed % 1000u) * 256u / 1000u) - radius / 3u);
            unsigned distance = phase & 127u;
            if (distance > 64u) distance = 128u - distance;
            glow = distance < 24u ? (24u - distance) * 255u / 24u : 0u;
            glow = glow * glow / 255u;
            encode_effect(p, ((glow*20u/255u) << 16) |
                         ((glow*16u/255u) << 8) | (glow*32u/255u));

        }
    }
    show();
}

static void print_status(char pattern, bool running, uint32_t fps_x10, uint32_t elapsed)
{
    char message[256];
    unsigned bpm=tempo_bpm(&music_tempo,elapsed), pulses=0;
    for (unsigned i=0;i<4u;++i)
        if (music_pulses[i].power && elapsed-music_pulses[i].start<1500u) ++pulses;
    unsigned rpm_x10=music_speed*600u/256u;
    snprintf(message,sizeof(message),
             "MODE=%c %s FPS=%lu.%lu BPM=%u LOCK=%u CONF=%u%% PERIOD=%lums "
             "LEVEL=%lu RAW=%lu EDGE=%lu AVG=%lu LOUD=%u ACTIVE=%lu%% SIGNAL=%u RPM=%u.%u PULSES=%u HITS=%lu CLAPS=%lu\r\n",
             pattern,running ? "RUN" : "PAUSE",(unsigned long)(fps_x10/10u),(unsigned long)(fps_x10%10u),
             bpm,bpm!=0,bpm ? music_tempo.confidence : 0,(unsigned long)(bpm ? music_tempo.period : 0),
             (unsigned long)microphone_level(),(unsigned long)microphone_raw(),
             (unsigned long)microphone_edge(),(unsigned long)music_raw_average,music_loud,
             (unsigned long)(music_mix*100u/65535u),audio_gate_open(&music_gate,elapsed),rpm_x10/10u,rpm_x10%10u,pulses,
             (unsigned long)music_onsets,(unsigned long)music_claps);
    usb_console_write(message);
}
static void print_spectrum(void)
{
    char message[144];
    snprintf(message,sizeof(message),"SPECTRUM [63-126,126-252,252-504,504-1008,1-2k,2-4k,4-6k,6-8k] %u,%u,%u,%u,%u,%u,%u,%u DOM=%u\r\n",
             spectrum_band(0),spectrum_band(1),spectrum_band(2),spectrum_band(3),
             spectrum_band(4),spectrum_band(5),spectrum_band(6),spectrum_band(7),spectrum_dominant()+1u);
    usb_console_write(message);
}

int main(void)
{
    init();
    delay_ms(1);
    uint32_t elapsed = 0;
    char pattern = 'm';
    uint32_t pulse_start = 0;
    unsigned pulse_power = 0, previous_level = 0;
    bool running = true, was_connected = false, telemetry = true;
    microphone_init();
    /* Pushbutton PB7 -> GND; internal pull-up, no external resistor required. */
    GPIOB->MODER &= ~(3u<<14);
    GPIOB->PUPDR = (GPIOB->PUPDR & ~(3u<<14)) | (1u<<14);
    mode_button_t button={0};
    draw_animation(elapsed, pattern, 0, pulse_start, pulse_power);
    usb_console_init();
    uint32_t last_step = usb_console_millis();
    uint32_t fps_start = last_step, frame_count = 0, fps_x10 = 0, last_report = last_step;
    bool report_spectrum = false;
    for (;;) {
        usb_console_task();
        microphone_update();
        bool connected = usb_console_connected();
        if (connected && !was_connected)
            usb_console_write("1/m music; 2/s circle; 3/f fire; 4/w vortex; 5/a aurora; 6/p ripples; 7/n nebula; 8/l lightning; 9/b pendulum; 0/c collision; z eclipse; r rain; h core; +/- next/prev; space pause; ? status; t telemetry\r\n");
        was_connected = connected;
        bool button_event=mode_button_press(&button,(GPIOB->IDR&(1u<<7))==0u,usb_console_millis());
        for (;;) {
            int key;
            if(button_event) { key='+';button_event=false; }
            else key=usb_console_read();
            if(key<0) break;
            key=animation_mode_command(pattern,key);
            if (animation_mode_valid(key)) {
                pattern = (char)key;
                elapsed = 0;
                effect_clock=effect_fraction=0;
                for (unsigned i=0; i<4u; ++i) music_pulses[i].power = 0;
                music_last_hit = music_last_clap = music_time = music_phase = 0;
                music_raw_average = music_previous_raw = music_envelope = music_loud = 0;
                music_mix = music_last_data = 0;
                music_bass=music_mid=music_high=music_flux_average=music_kick=0;
                music_spark_time=music_history_next=0;
                for(unsigned i=0;i<8u;++i) music_previous_bands[i]=0;
                for(unsigned i=0;i<16u;++i) music_history[i]=(music_frame_t){0};
                music_tempo = (tempo_t){0};
                music_gate = (audio_gate_t){0};
                music_onsets = music_claps = 0;
                fire_audio_power=fire_previous_loud=0;
                char chosen[24];
                snprintf(chosen,sizeof(chosen),"SELECTED=%c\r\n",pattern);
                usb_console_write(chosen);
                running = true;
                draw_animation(elapsed, pattern, microphone_level(), pulse_start, pulse_power);
                last_step = usb_console_millis();
            } else if (key == ' ') {
                running = !running;
                last_step = usb_console_millis();
            } else if (key == 't') {
                telemetry = !telemetry;
                usb_console_write(telemetry ? "TELEMETRY ON\r\n" : "TELEMETRY OFF\r\n");
            } else if (key != '?') {
                continue;
            }
            print_status(pattern,running,fps_x10,elapsed);
        }
        uint32_t now = usb_console_millis();
        if (running) {
            uint32_t frame_dt=now-last_step;
            elapsed += frame_dt;
            last_step = now;
            unsigned current_level = microphone_level();
            music_update(elapsed,current_level);
            unsigned rate=48u+current_level*3u+music_loud*2u;
            if(frame_dt>100u) frame_dt=100u;
            effect_fraction+=frame_dt*rate;
            effect_clock+=effect_fraction>>8;
            effect_fraction&=255u;
            if(pattern=='f') {
                if(music_loud>35u && music_loud>fire_previous_loud+15u && elapsed-fire_audio_start>200u) {
                    fire_audio_start=elapsed;
                    fire_audio_power=100u+music_loud*155u/255u;
                }
                fire_previous_loud=music_loud;
            }
            if (pattern == 'm' && current_level > 28u &&
                current_level > previous_level + 8u && (uint32_t)(elapsed - pulse_start) > 160u) {
                pulse_start = elapsed;
                pulse_power = current_level;
            }
            previous_level = current_level;
            draw_animation(elapsed, pattern, microphone_level(), pulse_start, pulse_power);
            ++frame_count;
            uint32_t end = usb_console_millis();
            uint32_t duration = end - fps_start;
            if (duration >= 1000u) {
                fps_x10 = frame_count * 10000u / duration;
                frame_count = 0;
                fps_start = end;
            }
        } else {
            fps_start = now;
            frame_count = 0;
            fps_x10 = 0;
        }
        if (connected && telemetry && usb_console_millis()-last_report>=500u) {
            if (report_spectrum) print_spectrum();
            else print_status(pattern,running,fps_x10,elapsed);
            report_spectrum=!report_spectrum;
            last_report=usb_console_millis();
        }
    }
}
