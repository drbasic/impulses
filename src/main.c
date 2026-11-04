#include <stdint.h>
#include "stm32g0xx.h"
#include "ws2812_parallel.h"
#include "animation.h"
#include "flame_geometry.h"
#include "zigzag_path.h"
#include "usb_console.h"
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

static uint32_t fire_color(unsigned x, unsigned y, uint32_t elapsed)
{
    /* Camera-derived coordinates: y grows downward. Keeping all time
     * dependence in the same positive phase makes every plume rise. */
    unsigned column = x / 24u;
    unsigned phase = (y * 2u + elapsed / 9u + column * 43u) & 255u;
    unsigned tongue = fire_wave(phase);
    tongue = tongue > 92u ? (tongue - 92u) * 255u / 162u : 0u;
    tongue = tongue * tongue / 255u;
    /* A steady low ember bed at the bottom and fading flame at the top. */
    unsigned fuel = 100u + y * 155u / 255u;
    unsigned heat = tongue * fuel / 255u;
    unsigned embers = y > 190u ? (y - 190u) * 55u / 65u : 0u;
    if (embers > heat) heat = embers;
    unsigned red = heat * 32u / 255u;
    unsigned green = heat > 85u ? (heat - 85u) * 14u / 170u : 0u;
    unsigned blue = heat > 225u ? (heat - 225u) * 2u / 30u : 0u;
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

static uint32_t excitation_color(uint16_t p, uint32_t elapsed)
{
    uint16_t position = zigzag_progress[p];
    if (position == ZIGZAG_NONE) return 0;
    /* Travel across the entire folded path in about 2.6 seconds. The extra
     * travel allows the tail to disappear cleanly before the next pulse. */
    int head = (int)(((elapsed % 3250u) * 1024u / 2600u)) - 128;
    int distance = head - (int)position;
    if (distance < -22 || distance > 145) return 0;
    unsigned intensity;
    if (distance < 0) intensity = (unsigned)(distance + 22) * 255u / 22u;
    else intensity = (unsigned)(145 - distance) * 255u / 145u;
    intensity = intensity * intensity / 255u;
    /* A cool core and diffuse blue-violet tail, deliberately low brightness. */
    unsigned red = intensity * 14u / 255u;
    unsigned green = intensity * 23u / 255u;
    unsigned blue = intensity * 36u / 255u;
    return (red << 16) | (green << 8) | blue;
}

static void draw_animation(uint32_t elapsed, char mode)
{
    for (uint32_t led = 0; led < LED_COUNT; ++led) {
        encode(0, led, 0, 0, 0);
        encode(1, led, 0, 0, 0);
    }
    for (uint16_t p = 0; p < ROUTE_LED_COUNT; ++p) {
        int x = (int)flame_xy[p][0] - 128;
        int y = (int)flame_xy[p][1] - 128;
        unsigned radius = integer_sqrt((unsigned)(x*x + y*y));
        unsigned glow;
        if (mode == 'e') {
            encode_route(p, excitation_color(p, elapsed));
        } else if (mode == 's') {
            encode_route(p, linked_color(p, x, y, elapsed));
        } else if (mode == 'f') {
            encode_route(p, fire_color(flame_xy[p][0], flame_xy[p][1], elapsed));
        } else if (mode == 'w') {
            uint8_t phase = (uint8_t)(vortex_angle(x, y) - elapsed / 9u - radius / 3u);
            unsigned distance = phase & 127u;
            if (distance > 64u) distance = 128u - distance;
            glow = distance < 24u ? (24u - distance) * 255u / 24u : 0u;
            glow = glow * glow / 255u;
            encode_route(p, ((glow*20u/255u) << 16) |
                         ((glow*16u/255u) << 8) | (glow*32u/255u));

        }
    }
    show();
}

int main(void)
{
    init();
    delay_ms(1);
    uint32_t elapsed = 0;
    char pattern = 'f';
    bool running = true, was_connected = false;
    draw_animation(elapsed, pattern);
    usb_console_init();
    uint32_t last_step = usb_console_millis();
    for (;;) {
        usb_console_task();
        bool connected = usb_console_connected();
        if (connected && !was_connected)
            usb_console_write("e excitation; s circle and zigzag; f fire; w vortex; space pause; ? status\r\n");
        was_connected = connected;
        int key;
        while ((key = usb_console_read()) >= 0) {
            if (key == 'e' || key == 's' || key == 'f' || key == 'w') {
                pattern = (char)key;
                elapsed = 0;
                running = true;
                draw_animation(elapsed, pattern);
                last_step = usb_console_millis();
            } else if (key == ' ') {
                running = !running;
                last_step = usb_console_millis();
            } else if (key != '?') {
                continue;
            }
            char message[40];
            snprintf(message, sizeof(message), "PATTERN=%c RUNNING=%u\r\n", pattern, running);
            usb_console_write(message);
        }
        uint32_t now = usb_console_millis();
        if (running && (uint32_t)(now - last_step) >= 35u) {
            elapsed += now - last_step;
            draw_animation(elapsed, pattern);
            last_step = now;
        }
    }
}
