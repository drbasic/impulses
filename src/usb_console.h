#ifndef USB_CONSOLE_H
#define USB_CONSOLE_H

#include <stdbool.h>
#include <stdint.h>

void usb_console_init(void);
void usb_console_task(void);
bool usb_console_connected(void);
int usb_console_read(void);
void usb_console_write(const char *text);
uint32_t usb_console_millis(void);

#endif
