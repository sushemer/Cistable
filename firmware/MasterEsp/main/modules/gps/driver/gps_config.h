#include "driver/uart.h"
#include "node_board.h"
#include "cisterna_parameters.h"

// Valores de menuconfig > Cisterna LTR > GPS y vigencia de lecturas.
#define GPS_UART_PORT ((uart_port_t)CONFIG_CISTABLE_GPS_UART_PORT)
#define GPS_UART_BAUD_RATE                  CONFIG_CISTERNA_GPS_BAUD_RATE
#define GPS_UART_RXD                        NODE_GPS_RX         // TX del GPS conectado al RX del ESP32
#define GPS_UART_TXD (NODE_GPS_TX >= 0 ? NODE_GPS_TX : UART_PIN_NO_CHANGE)

// Criterios iniciales para evaluar las lecturas; confirmar con los registros.
#define GPS_EXPECTED_PERIOD_MS              CONFIG_CISTERNA_GPS_EXPECTED_PERIOD_MS
#define GPS_MAX_AGE_MS                      CONFIG_CISTERNA_GPS_MAX_AGE_MS
#define GPS_MAX_EPOCH_SKEW_MS               CONFIG_CISTERNA_GPS_MAX_SKEW_MS
#define GPS_MIN_SATELLITES                  CONFIG_CISTERNA_GPS_MIN_SATELLITES
#define GPS_MAX_HDOP                        (CONFIG_CISTERNA_GPS_MAX_HDOP_DECI / 10.0f)

// Límites provisionales para analizar las pruebas.
#define GPS_SPEED_MAX_KMH                   ((float)CONFIG_CISTERNA_GPS_SPEED_MAX_KMH)
#define GPS_SPEED_MAX_ACCEL_KMH_S           (CONFIG_CISTERNA_GPS_ACCEL_MAX_DECI / 10.0f)
#define GPS_SPEED_CONFIRM_TOLERANCE_KMH     (CONFIG_CISTERNA_GPS_CONFIRM_TOLERANCE_DECI / 10.0f)

#define GPS_RX_BUFFER_SIZE                  2048       // Espacio del búfer de recepción UART
#define GPS_LINE_SIZE                       128        // Tamaño máximo de una línea NMEA

#define GPS_LOG_INTERVAL_MS                 1000       // Intervalo entre mensajes periódicos de estado

#pragma once

