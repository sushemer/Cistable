#pragma once
/* Configuración efectiva: menuconfig > Cistable: hardware y comunicación. */
#include "board_pin_validation.h"
#include "node_runtime_config.h"
#ifdef NODE_PINOUT_CONFIRMED
#undef NODE_PINOUT_CONFIRMED
#endif
#define NODE_PINOUT_CONFIRMED CONFIG_CISTABLE_PINOUT_CONFIRMED
#ifdef NODE_IMU_MOSI
#undef NODE_IMU_MOSI
#endif
#define NODE_IMU_MOSI CONFIG_CISTABLE_GPIO_IMU_MOSI
#ifdef NODE_IMU_MISO
#undef NODE_IMU_MISO
#endif
#define NODE_IMU_MISO CONFIG_CISTABLE_GPIO_IMU_MISO
#ifdef NODE_IMU_SCLK
#undef NODE_IMU_SCLK
#endif
#define NODE_IMU_SCLK CONFIG_CISTABLE_GPIO_IMU_SCLK
#ifdef NODE_IMU_CS
#undef NODE_IMU_CS
#endif
#define NODE_IMU_CS CONFIG_CISTABLE_GPIO_IMU_CS
#ifdef NODE_IMU_HINT
#undef NODE_IMU_HINT
#endif
#define NODE_IMU_HINT CONFIG_CISTABLE_GPIO_IMU_HINT
#ifdef NODE_IMU_RST
#undef NODE_IMU_RST
#endif
#define NODE_IMU_RST CONFIG_CISTABLE_GPIO_IMU_RST
#ifdef NODE_LCD_SCLK
#undef NODE_LCD_SCLK
#endif
#define NODE_LCD_SCLK CONFIG_CISTABLE_GPIO_LCD_SCLK
#ifdef NODE_LCD_MOSI
#undef NODE_LCD_MOSI
#endif
#define NODE_LCD_MOSI CONFIG_CISTABLE_GPIO_LCD_MOSI
#ifdef NODE_LCD_MISO
#undef NODE_LCD_MISO
#endif
#define NODE_LCD_MISO CONFIG_CISTABLE_GPIO_LCD_MISO
#ifdef NODE_LCD_CS
#undef NODE_LCD_CS
#endif
#define NODE_LCD_CS CONFIG_CISTABLE_GPIO_LCD_CS
#ifdef NODE_LCD_DC
#undef NODE_LCD_DC
#endif
#define NODE_LCD_DC CONFIG_CISTABLE_GPIO_LCD_DC
#ifdef NODE_LCD_RST
#undef NODE_LCD_RST
#endif
#define NODE_LCD_RST CONFIG_CISTABLE_GPIO_LCD_RST
#ifdef NODE_GPS_RX
#undef NODE_GPS_RX
#endif
#define NODE_GPS_RX CONFIG_CISTABLE_GPIO_GPS_RX
#ifdef NODE_GPS_TX
#undef NODE_GPS_TX
#endif
#define NODE_GPS_TX CONFIG_CISTABLE_GPIO_GPS_TX
#ifdef NODE_BUTTON
#undef NODE_BUTTON
#endif
#define NODE_BUTTON (CONFIG_CISTABLE_BUTTON_ENABLED ? CONFIG_CISTABLE_GPIO_BUTTON : -1)
#ifdef NODE_ASSUME_FULL_TANK
#undef NODE_ASSUME_FULL_TANK
#endif
#define NODE_ASSUME_FULL_TANK CONFIG_CISTABLE_MASTER_ASSUME_FULL
#ifdef NODE_SLAVE_MAC_TEXT
#undef NODE_SLAVE_MAC_TEXT
#endif
#define NODE_SLAVE_MAC_TEXT CONFIG_CISTABLE_PEER_MAC
static inline bool node_pinout_valid(void)
{
    const node_pin_t pins[] = {
        {NODE_LCD_SCLK, true, false},
        {NODE_LCD_MOSI, true, false},
        {NODE_LCD_MISO, false, true},
        {NODE_LCD_CS, true, false},
        {NODE_LCD_DC, true, false},
        {NODE_LCD_RST, true, true},
        {NODE_IMU_MOSI, true, false},
        {NODE_IMU_MISO, false, false},
        {NODE_IMU_SCLK, true, false},
        {NODE_IMU_CS, true, false},
        {NODE_IMU_HINT, false, false},
        {NODE_IMU_RST, true, false},
        {NODE_GPS_RX, false, false},
        {NODE_GPS_TX, true, true},
        {NODE_BUTTON, false, true},
    };
    if (!NODE_PINOUT_CONFIRMED || !node_pins_valid(pins, sizeof(pins)/sizeof(pins[0]))) return false;
    return true;
}
