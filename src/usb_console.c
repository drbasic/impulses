#include "stm32g0xx.h"
#include "tusb.h"
#include "usb_console.h"

static volatile uint32_t milliseconds;

uint32_t usb_console_millis(void)
{
    return milliseconds;
}

void SysTick_Handler(void)
{
    ++milliseconds;
}

uint32_t tusb_time_millis_api(void)
{
    return milliseconds;
}

void USB_UCPD1_2_IRQHandler(void)
{
    tud_int_handler(0);
}

void usb_console_init(void)
{
    RCC->CR |= RCC_CR_HSI48ON;
    while ((RCC->CR & RCC_CR_HSI48RDY) == 0u) {
    }
    /* USBSEL=0 selects HSI48. PA11/PA12 use their dedicated USB function. */
    RCC->CCIPR2 &= ~RCC_CCIPR2_USBSEL;
    PWR->CR2 |= PWR_CR2_USV;
    RCC->APBENR1 |= RCC_APBENR1_USBEN | RCC_APBENR1_CRSEN;
    (void)RCC->APBENR1;
    /* Trim HSI48 from USB SOF: 48 MHz / 1 kHz - 1. */
    CRS->CFGR = 47999u | (34u << CRS_CFGR_FELIM_Pos) | CRS_CFGR_SYNCSRC_1;
    CRS->CR |= CRS_CR_AUTOTRIMEN | CRS_CR_CEN;
    SysTick->CTRL |= SysTick_CTRL_TICKINT_Msk;
    NVIC_SetPriority(USB_UCPD1_2_IRQn, 2);
    tusb_init();
}

void usb_console_task(void)
{
    tud_task();
    tud_cdc_write_flush();
}

bool usb_console_connected(void)
{
    return tud_cdc_connected();
}

int usb_console_read(void)
{
    return tud_cdc_available() ? tud_cdc_read_char() : -1;
}

void usb_console_write(const char *text)
{
    if (tud_cdc_connected()) {
        tud_cdc_write_str(text);
        tud_cdc_write_flush();
    }
}
