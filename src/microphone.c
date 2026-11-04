#include <stdint.h>
#include "stm32g0xx.h"
#include "microphone.h"
#include "spectrum.h"
#include "audio_filter.h"

/* 512 stereo frames: two 16-bit DMA transfers per 32-bit I2S slot.
 * DMA1 channel 1 remains dedicated to the two LED outputs. */
#define AUDIO_WORDS 2048u
static volatile uint16_t samples[AUDIO_WORDS];
static volatile uint32_t block_energy, blocks, block_edge;
static audio_dc_filter_t dc_left;
static uint32_t level, reference = 192u;

static void consume(unsigned start)
{
    uint32_t energy = 0, edge = 0;
    static int32_t previous;
    volatile int16_t *capture=spectrum_capture_begin();
    for (unsigned i = start; i < start + AUDIO_WORDS / 2u; i += 4u) {
        int32_t sample = (int16_t)samples[i]; /* high half, left slot (L/R=GND) */
        int32_t difference = sample - previous;
        previous = sample;
        edge += difference < 0 ? (uint32_t)-difference : (uint32_t)difference;
        int32_t value = audio_dc_filter(&dc_left,(int16_t)sample);
        if (capture) capture[(i-start)/4u]=(int16_t)sample;
        energy += value < 0 ? (uint32_t)-value : (uint32_t)value;
    }
    if (capture) spectrum_capture_end();
    block_energy = energy / (AUDIO_WORDS / 8u);
    block_edge = edge / (AUDIO_WORDS / 8u);
    ++blocks;
}

void DMA1_Channel2_3_IRQHandler(void)
{
    uint32_t flags = DMA1->ISR;
    if (flags & DMA_ISR_HTIF2) { DMA1->IFCR = DMA_IFCR_CHTIF2; consume(0); }
    if (flags & DMA_ISR_TCIF2) { DMA1->IFCR = DMA_IFCR_CTCIF2; consume(AUDIO_WORDS / 2u); }
    if (flags & DMA_ISR_TEIF2) { DMA1->IFCR = DMA_IFCR_CTEIF2; }
}

void microphone_init(void)
{
    RCC->IOPENR |= RCC_IOPENR_GPIOBEN;
    RCC->AHBENR |= RCC_AHBENR_DMA1EN;
    RCC->APBENR1 |= RCC_APBENR1_SPI2EN;
    (void)RCC->APBENR1;
    /* AF0: PB12 WS, PB13 CK, PB15 SD. VDD=3.3V, L/R=GND. */
    GPIOB->MODER = (GPIOB->MODER & ~((3u<<24)|(3u<<26)|(3u<<30))) |
                    (2u<<24)|(2u<<26)|(2u<<30);
    GPIOB->AFR[1] &= ~((15u<<16)|(15u<<20)|(15u<<28));
    GPIOB->PUPDR &= ~((3u<<24)|(3u<<26)|(3u<<30));
    GPIOB->OSPEEDR |= (3u<<24)|(3u<<26);
    RCC->CCIPR2 &= ~RCC_CCIPR2_I2S2SEL; /* SYSCLK = 64 MHz */
    SPI2->I2SCFGR = 0;
    SPI2->CR1 = 0;
    SPI2->CR2 = 0;
    /* I2S 32-bit stereo, 64 MHz/(64*62) = 16.13 kHz. */
    SPI2->I2SPR = 31u;
    SPI2->I2SCFGR = SPI_I2SCFGR_I2SMOD | SPI_I2SCFGR_I2SCFG |
                     SPI_I2SCFGR_DATLEN_1 | SPI_I2SCFGR_CHLEN;
    DMA1_Channel2->CCR = 0;
    DMA1->IFCR = DMA_IFCR_CGIF2;
    DMAMUX1_Channel1->CCR = 18u; /* SPI2_RX */
    DMA1_Channel2->CPAR = (uint32_t)&SPI2->DR;
    DMA1_Channel2->CMAR = (uint32_t)samples;
    DMA1_Channel2->CNDTR = AUDIO_WORDS;
    DMA1_Channel2->CCR = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_MSIZE_0 |
                         DMA_CCR_PSIZE_0 | DMA_CCR_HTIE | DMA_CCR_TCIE | DMA_CCR_TEIE |
                         DMA_CCR_PL_0;
    NVIC_SetPriority(DMA1_Channel2_3_IRQn, 1);
    NVIC_EnableIRQ(DMA1_Channel2_3_IRQn);
    DMA1_Channel2->CCR |= DMA_CCR_EN;
    SPI2->CR2 |= SPI_CR2_RXDMAEN;
    SPI2->I2SCFGR |= SPI_I2SCFGR_I2SE;
}

void microphone_update(void)
{
    spectrum_process();
    static uint32_t seen;
    uint32_t current = blocks;
    if (current == seen) return;
    seen = current;
    uint32_t raw = block_energy;
    if (raw > reference) reference = raw;
    else if (reference > 192u) reference -= (reference - 192u) / 128u + 1u;
    uint32_t target = raw <= 18u ? 0u : (raw - 18u) * 255u / (reference * 2u);
    if (target > 255u) target = 255u;
    if (target > level) level = (level + target * 3u) / 4u;
    else level = (level * 7u + target) / 8u;
}
uint32_t microphone_level(void) { return level; }
uint32_t microphone_raw(void) { return block_energy; }
uint32_t microphone_blocks(void) { return blocks; }

uint32_t microphone_edge(void) { return block_edge; }
