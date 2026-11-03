#include <stdint.h>
#include "stm32g0xx.h"
#include "ws2812_parallel.h"
#include "console_state.h"
#include "animation.h"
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

static void draw_points(const console_state_t *state)
{
    for (uint32_t led = 0; led < LED_COUNT; ++led) {
        encode(0, led, led == state->red ? 64 : 0, 0, 0);
        encode(1, led, 0, 0, led == state->blue ? 64 : 0);
    }
    show();
}

static void print_status(const console_state_t *state)
{
    char text[80];
    snprintf(text, sizeof(text), "RED(A7)=%u  BLUE(A6)=%u  [0..%u]\r\n",
             (unsigned)state->red, (unsigned)state->blue, LED_COUNT - 1u);
    usb_console_write(text);
}

static void encode_route(uint16_t position, uint32_t rgb)
{
    encode(animation_lane(position), animation_index(position),
           (uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb);
}

static void draw_animation(uint32_t elapsed)
{
    for (uint32_t led = 0; led < LED_COUNT; ++led) {
        encode(0, led, 0, 0, 0);
        encode(1, led, 0, 0, 0);
    }
    /* Independent clocks: one physical pixel per step, no skipped addresses. */
    static const uint16_t periods[] = {9, 12, 16, 21, 27, 35};
    static const uint32_t colors[] = {
        0xc00000u, 0x00c000u, 0x0000c0u,
        0xc08000u, 0xc000c0u, 0x00c0c0u
    };
    for (unsigned point = 0; point < 6; ++point) {
        uint16_t position = (elapsed / periods[point] +
                             point * ROUTE_LED_COUNT / 6u) % ROUTE_LED_COUNT;
        encode_route(position, colors[point]);
    }
    show();
}

int main(void)
{
    init();
    delay_ms(1);
    console_state_t state = {0, 0};
    uint32_t elapsed = 0;
    bool automatic = true, was_connected = false;
    draw_animation(elapsed);
    usb_console_init();
    uint32_t last_step = usb_console_millis();
    for (;;) {
        usb_console_task();
        bool connected = usb_console_connected();
        if (connected && !was_connected) {
            usb_console_write("Six fast points: 9/12/16/21/27/35 ms/pixel, no reflections.\r\n"
                              "a: animation; space: pause; "
                              "1/2 red; 3/4 blue (manual); 0: restart; ?: status\r\n");
        }
        was_connected = connected;
        int key;
        while ((key = usb_console_read()) >= 0) {
            if (key == 'a' || key == '0') {
                automatic = true;
                if (key == '0') elapsed = 0;
                draw_animation(elapsed);
                last_step = usb_console_millis();
            } else if (key == ' ') {
                automatic = !automatic;
                last_step = usb_console_millis();
            } else if (key >= '1' && key <= '4') {
                automatic = false;
                console_key(&state, (char)key, LED_COUNT);
                if (state.red >= RED_LED_COUNT) state.red = RED_LED_COUNT - 1;
                draw_points(&state);
                print_status(&state);
            } else if (key == '?') {
                char message[100];
                snprintf(message, sizeof(message), "AUTO=%u POINTS=6 STEPS=9,12,16,21,27,35ms\r\n",
                         automatic);
                usb_console_write(message);
            }
        }
        uint32_t now = usb_console_millis();
        if (automatic && (uint32_t)(now - last_step) >= 8u) {
            elapsed += now - last_step;
            draw_animation(elapsed);
            last_step = now;
        }
    }
}
