#pragma once

#include "esp_err.h"
#include "recording_session.h"

esp_err_t sd_recorder_start(esp_err_t (*mount_card)(), void (*unmount_card)());
bool sd_recorder_ready();
void sd_recorder_receive(const uint8_t *source_mac, const uint8_t *expected_mac,
                         const uint8_t *data, int length);
void sd_recorder_rear(int64_t read_us, const recording::RearSample &sample);
void sd_recorder_water(int64_t read_us, const recording::WaterSample &sample);
void sd_recorder_tx_result(bool success);
void sd_recorder_tx_skipped();
