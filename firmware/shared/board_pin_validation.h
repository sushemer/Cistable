#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "sdkconfig.h"
#include "driver/gpio.h"

typedef struct { int gpio; bool output; bool optional; } node_pin_t;

static inline bool node_pins_valid(const node_pin_t *pins, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        const int pin = pins[i].gpio;
        if (pins[i].optional && pin == -1) continue;
        if (pin < 0 || !GPIO_IS_VALID_GPIO(pin) ||
            (pins[i].output && !GPIO_IS_VALID_OUTPUT_GPIO(pin))) return false;
#if CONFIG_IDF_TARGET_ESP32S3
        // WROOM-1 N16R8: internal flash/PSRAM pins are unavailable on the headers.
        if (pin >= 26 && pin <= 37) return false;
#if CONFIG_ESP_CONSOLE_UART_DEFAULT
        if (pin == 43 || pin == 44) return false;
#endif
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG || CONFIG_ESP_CONSOLE_USB_CDC
        if (pin == 19 || pin == 20) return false;
#endif
#endif
        for (size_t j = 0; j < i; ++j) if (pins[j].gpio == pin) return false;
    }
    return true;
}
