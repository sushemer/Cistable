#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { MASTER_SERIAL_DIAGNOSTIC=1, MASTER_SERIAL_REAR, MASTER_SERIAL_CALIBRATION, MASTER_SERIAL_LEGACY };
typedef struct {
    int64_t received_us;
    uint16_t length;
    uint8_t kind;
    uint8_t data[250];
} master_serial_record_t;

/* Formato de texto del monitor; no cambia los paquetes ESP-NOW. */
bool master_serial_format(const master_serial_record_t *record,char *text,size_t capacity);
int master_serial_start(void);
bool master_serial_ready(void);
void master_serial_submit(unsigned kind,int64_t received_us,const void *data,size_t length);
