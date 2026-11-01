#include <stdint.h>
#include "stm32g0xx.h"

#define LED_COUNT 144u
/* Rainbow load sweep for an external 5 V / 5 A supply.
 * At 100% brightness the repeating 12-pixel rainbow averages about
 * 1.5 active channels: 144 * 30 mA = 4.32 A, plus idle consumption.
 * This is an estimate, not current limiting or temperature protection.
 * Full white would require a different supply budget (up to 8.64 A).
 */
#define TEST_STAGES 48u
#define PIXELS_PER_STAGE 3u
#define MAX_BRIGHTNESS 255u
#define FRAMES_PER_STAGE 80u
#define FRAME_DELAY_MS 20u

_Static_assert(TEST_STAGES * PIXELS_PER_STAGE == LED_COUNT,
               "The final stage must light the entire strip");
_Static_assert(MAX_BRIGHTNESS <= 255u,
               "Brightness must fit in one byte");
#define RESET_BYTES 200u /* 400 us low at 4 MHz, including newer strips. */

static uint8_t frame[LED_COUNT * 15u + RESET_BYTES];

static void delay_ms(uint32_t ms)
{
    while (ms-- != 0u) {
        SysTick->VAL = 0;
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0u) {
        }
    }
}

static void init(void)
{
    /* Use HSI16 explicitly: APB and SPI source are both 16 MHz. */
    RCC->CR |= RCC_CR_HSION;
    while ((RCC->CR & RCC_CR_HSIRDY) == 0u) {
    }
    RCC->CR &= ~RCC_CR_HSIDIV;
    RCC->CFGR &= ~(RCC_CFGR_SW | RCC_CFGR_HPRE | RCC_CFGR_PPRE);
    while ((RCC->CFGR & RCC_CFGR_SWS) != 0u) {
    }
    SystemCoreClock = 16000000u;
    SysTick->LOAD = 16000u - 1u;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
    RCC->APBENR2 |= RCC_APBENR2_SPI1EN;
    (void)RCC->APBENR2;
    GPIOA->MODER = (GPIOA->MODER & ~(3u << 14)) | (2u << 14);
    GPIOA->OTYPER &= ~(1u << 7);
    GPIOA->OSPEEDR |= 3u << 14;
    GPIOA->PUPDR &= ~(3u << 14);
    GPIOA->AFR[0] &= ~(15u << 28); /* PA7: AF0, SPI1_MOSI. */
    SPI1->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI |
                SPI_CR1_BR_0 | SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE;
    SPI1->CR2 = (7u << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
    SPI1->CR1 |= SPI_CR1_SPE;
}

/* GRB, MSB first; 0 -> 10000 (250 ns high), 1 -> 11100 (750 ns). */
static void encode(uint32_t led, uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t color = ((uint32_t)g << 16) | ((uint32_t)r << 8) | b;
    uint32_t packed = 0;
    uint32_t bits = 0;
    uint32_t out = led * 15u;
    for (uint32_t bit = 0; bit < 24u; ++bit) {
        packed = (packed << 5) | ((color & 0x800000u) ? 0x1cu : 0x10u);
        color <<= 1;
        bits += 5u;
        if (bits >= 8u) {
            bits -= 8u;
            frame[out++] = (uint8_t)(packed >> bits);
        }
    }
}

static void show(void)
{
    for (uint32_t i = 0; i < sizeof(frame); ++i) {
        while ((SPI1->SR & SPI_SR_TXE) == 0u) {
        }
        *(__IO uint8_t *)&SPI1->DR = frame[i];
    }
    while ((SPI1->SR & SPI_SR_BSY) != 0u) {
    }
}

static void clear_strip(void)
{
    for (uint32_t i = 0; i < LED_COUNT; ++i) {
        encode(i, 0, 0, 0);
    }
    show();
}

static void encode_rainbow(uint32_t led, uint32_t hue, uint8_t brightness)
{
    hue %= 1536u;
    uint8_t up = (uint8_t)(hue % 256u);
    uint8_t down = 255u - up;
    uint8_t r = 0, g = 0, b = 0;
    switch (hue / 256u) {
    case 0: r = 255; g = up; break;
    case 1: r = down; g = 255; break;
    case 2: g = 255; b = up; break;
    case 3: g = down; b = 255; break;
    case 4: r = up; b = 255; break;
    default: r = 255; b = down; break;
    }
    encode(led, (uint32_t)r * brightness / 255u,
           (uint32_t)g * brightness / 255u,
           (uint32_t)b * brightness / 255u);
}

int main(void)
{
    init();
    delay_ms(1);
    clear_strip();

    uint32_t position = 0;
    uint32_t hue = 0;
    /* Repeat immediately after maximum, preserving motion and colour phase. */
    for (uint32_t stage = 1; ; stage = stage % TEST_STAGES + 1u) {
        uint32_t lit = stage * PIXELS_PER_STAGE;
        uint8_t brightness = (uint8_t)(stage * MAX_BRIGHTNESS / TEST_STAGES);
        for (uint32_t tick = 0; tick < FRAMES_PER_STAGE; ++tick) {
            for (uint32_t i = 0; i < LED_COUNT; ++i) {
                uint32_t offset = (i + LED_COUNT - position) % LED_COUNT;
                if (offset < lit) {
                    encode_rainbow(i, hue + offset * 128u, brightness);
                } else {
                    encode(i, 0, 0, 0);
                }
            }
            show();
            delay_ms(FRAME_DELAY_MS);
            position = (position + 1u) % LED_COUNT;
            hue = (hue + 4u) % 1536u;
        }
    }
}
