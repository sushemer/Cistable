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
#ifdef NODE_SD_MOSI
#undef NODE_SD_MOSI
#endif
#define NODE_SD_MOSI CONFIG_CISTABLE_GPIO_SD_MOSI
#ifdef NODE_SD_MISO
#undef NODE_SD_MISO
#endif
#define NODE_SD_MISO CONFIG_CISTABLE_GPIO_SD_MISO
#ifdef NODE_SD_SCLK
#undef NODE_SD_SCLK
#endif
#define NODE_SD_SCLK CONFIG_CISTABLE_GPIO_SD_SCLK
#ifdef NODE_SD_CS
#undef NODE_SD_CS
#endif
#define NODE_SD_CS CONFIG_CISTABLE_GPIO_SD_CS
#ifdef NODE_RS485_TX
#undef NODE_RS485_TX
#endif
#define NODE_RS485_TX CONFIG_CISTABLE_GPIO_RS485_TX
#ifdef NODE_RS485_RX
#undef NODE_RS485_RX
#endif
#define NODE_RS485_RX CONFIG_CISTABLE_GPIO_RS485_RX
#ifdef NODE_WATER_RELAY
#undef NODE_WATER_RELAY
#endif
#define NODE_WATER_RELAY CONFIG_CISTABLE_GPIO_WATER_RELAY
#ifdef NODE_MASTER_MAC_TEXT
#undef NODE_MASTER_MAC_TEXT
#endif
#define NODE_MASTER_MAC_TEXT CONFIG_CISTABLE_PEER_MAC
#ifdef NODE_WATER_MODE
#undef NODE_WATER_MODE
#endif
#define NODE_WATER_MODE CONFIG_CISTABLE_WATER_MODE
#ifdef NODE_WATER_TEST_LEVEL
#undef NODE_WATER_TEST_LEVEL
#endif
#define NODE_WATER_TEST_LEVEL (CONFIG_CISTABLE_WATER_FIXED_CENTI / 100.0f)
#ifdef NODE_WATER_RELAY_ENABLED
#undef NODE_WATER_RELAY_ENABLED
#endif
#define NODE_WATER_RELAY_ENABLED CONFIG_CISTABLE_RELAY_ACTIVE
#ifdef NODE_SD_ENABLED
#undef NODE_SD_ENABLED
#endif
#define NODE_SD_ENABLED CONFIG_CISTABLE_SD_ACTIVE
static inline bool node_pinout_valid(void)
{
    const node_pin_t pins[] = {
        {NODE_IMU_MOSI, true, false},
        {NODE_IMU_MISO, false, false},
        {NODE_IMU_SCLK, true, false},
        {NODE_IMU_CS, true, false},
        {NODE_IMU_HINT, false, false},
        {NODE_IMU_RST, true, false},
        {NODE_SD_ENABLED ? NODE_SD_MOSI : -1, true, !NODE_SD_ENABLED},
        {NODE_SD_ENABLED ? NODE_SD_MISO : -1, false, !NODE_SD_ENABLED},
        {NODE_SD_ENABLED ? NODE_SD_SCLK : -1, true, !NODE_SD_ENABLED},
        {NODE_SD_ENABLED ? NODE_SD_CS : -1, true, !NODE_SD_ENABLED},
    };
    if (!NODE_PINOUT_CONFIRMED || !node_pins_valid(pins, sizeof(pins)/sizeof(pins[0]))) return false;
    if (NODE_WATER_MODE < 0 || NODE_WATER_MODE > 3) return false;
    if (NODE_WATER_MODE == 2) {
        const node_pin_t water[] = {
            {NODE_RS485_TX, true, false},
            {NODE_RS485_RX, false, false},
            {NODE_WATER_RELAY_ENABLED ? NODE_WATER_RELAY : -1, true, !NODE_WATER_RELAY_ENABLED},
        };
        if (!node_pins_valid(water, sizeof(water)/sizeof(water[0]))) return false;
        for (size_t i=0; i<sizeof(pins)/sizeof(pins[0]); ++i)
            for (size_t j=0; j<sizeof(water)/sizeof(water[0]); ++j)
                if (water[j].gpio >= 0 && pins[i].gpio >= 0 && pins[i].gpio == water[j].gpio) return false;
    }
    return true;
}
