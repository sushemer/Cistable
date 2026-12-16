/**
 * @file main.cpp
 * @brief ESP32-S3 trasero: IMU SPI2, microSD SPI3, agua opcional y ESP-NOW.
 * El Master realiza el tare y el cálculo LTR. Los productores solo encolan
 * registros; sd_recorder es el único propietario de los archivos.
 */

#include <stdio.h>
#include <stdlib.h>
#include <cmath>
#include <algorithm>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/uart.h"
#include "BNO08x.hpp"
#include "network_client.h"
#include "node_board.h"
#include "esp_mac.h"

#define WATER_SENSOR_TEST_MODE (NODE_WATER_MODE == 1)
#define WATER_SENSOR_TEST_LEVEL NODE_WATER_TEST_LEVEL
#define WATER_FIXED_FULL (NODE_WATER_MODE == 3)
#define WATER_IS_SIMULATED (WATER_SENSOR_TEST_MODE || WATER_FIXED_FULL)

#include <cstring>
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "esp_random.h"
#include "rear_sensor_payload.h"
#include "driver/sdspi_host.h"
#include "master_telemetry_payload.h"
#include "sd_recorder.h"
#include "slosh_policy.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/uart.h"
#include "BNO08x.hpp"


#define BNO_SPI_HOST SPI2_HOST
#define PIN_SPI_MOSI ((gpio_num_t)NODE_IMU_MOSI)
#define PIN_SPI_MISO ((gpio_num_t)NODE_IMU_MISO)
#define PIN_SPI_SCK ((gpio_num_t)NODE_IMU_SCLK)
#define PIN_IMU1_CS ((gpio_num_t)NODE_IMU_CS)
#define PIN_IMU1_HINT ((gpio_num_t)NODE_IMU_HINT)
#define PIN_IMU1_RST ((gpio_num_t)NODE_IMU_RST)
#define SPI_CLOCK_SPEED_HZ CONFIG_CISTABLE_IMU_SPI_HZ
#define RS485_UART ((uart_port_t)CONFIG_CISTABLE_WATER_UART_PORT)
#define PIN_RS485_TX ((gpio_num_t)NODE_RS485_TX)
#define PIN_RS485_RX ((gpio_num_t)NODE_RS485_RX)
#define RS485_BAUD_RATE CONFIG_CISTABLE_WATER_BAUD
#define MODBUS_SLAVE_ADDRESS CONFIG_CISTABLE_MODBUS_ADDRESS
#define MODBUS_LEVEL_REGISTER CONFIG_CISTABLE_MODBUS_REGISTER
#define SENSOR_RELAY_GPIO ((gpio_num_t)NODE_WATER_RELAY)
#define RELAY_ACTIVE_LEVEL CONFIG_CISTABLE_RELAY_ACTIVE_LEVEL
#define SENSOR_ON_TIME_MS CONFIG_CISTABLE_WATER_ON_MS
#define SENSOR_OFF_TIME_MS CONFIG_CISTABLE_WATER_OFF_MS
#define MODBUS_POLL_PERIOD_MS CONFIG_CISTABLE_WATER_POLL_MS
#define FULL_TANK_VALUE (CONFIG_CISTABLE_WATER_FULL_CENTI / 100.0f)
#define PENDULUM_UPPER_VALUE (FULL_TANK_VALUE * 0.75f)
#define EMPTY_TANK_VALUE (FULL_TANK_VALUE * 0.10f)
#define REPORT_INTERVAL_US (CONFIG_CISTABLE_SLAVE_IMU_REPORT_MS * 1000UL)
#define ESPNOW_SEND_INTERVAL_MS CONFIG_CISTABLE_SLAVE_ESPNOW_MS
#define ESPNOW_CHANNEL CONFIG_CISTABLE_RADIO_CHANNEL

#define SD_SPI_HOST SPI3_HOST
#define PIN_SD_MISO ((gpio_num_t)NODE_SD_MISO)
#define PIN_SD_MOSI ((gpio_num_t)NODE_SD_MOSI)
#define PIN_SD_SCLK ((gpio_num_t)NODE_SD_SCLK)
#define PIN_SD_CS ((gpio_num_t)NODE_SD_CS)

#define SD_MOUNT_POINT "/sdcard"
#define SD_FREQ_KHZ CONFIG_CISTABLE_SD_SPI_KHZ
#define ESPNOW_RETRY_DELAY_US 100000LL
#define ESPNOW_ERROR_LOG_INTERVAL_US 1000000LL

static const char* TAG = "TANQUE";
static const char* SD_CAL_TAG = "SD_CAL";
static uint8_t CABIN_MAC[ESP_NOW_ETH_ALEN];
static sdmmc_card_t* tarjeta_sd = nullptr;
static bool sd_montada = false;
static SemaphoreHandle_t s_spi3_sd_mutex = nullptr;
static SemaphoreHandle_t s_espnow_tx_ready_sem = nullptr;

struct IMUState {
    float roll = NAN;
    float pitch = NAN;
    float yaw = NAN;
    float ax = NAN;
    float ay = NAN;
    float az = NAN;
    int64_t orientation_us = 0;
    int64_t acceleration_us = 0;
    bool initialized = false;
    bool valid = false;
    int64_t last_update_us = 0;
};

static BNO08x* imu1 = nullptr;
static IMUState imu_state;
static portMUX_TYPE state_mux = portMUX_INITIALIZER_UNLOCKED;
static float water_level = NAN;
static int64_t water_last_valid_us = 0;
static bool water_relay_on = false;
static bool rs485_valid = false;
static float full_tank_value = FULL_TANK_VALUE;
static float pendulum_upper_value = PENDULUM_UPPER_VALUE;
static float empty_tank_value = EMPTY_TANK_VALUE;
static float slosh_disable_low_pct = 5.0f;
static float slosh_disable_low_value = FULL_TANK_VALUE * 0.05f;
static bool s_config_valid = false;
SemaphoreHandle_t s_ap_send_sem = nullptr;
SemaphoreHandle_t s_ap_data_ready_sem = nullptr;
static SemaphoreHandle_t s_spi2_mutex = nullptr;
static SemaphoreHandle_t s_uart2_mutex = nullptr;

static esp_err_t montar_sd(void)
{
    if (s_spi3_sd_mutex == nullptr ||
        xSemaphoreTake(s_spi3_sd_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    esp_vfs_fat_sdmmc_mount_config_t montaje = {};
    montaje.format_if_mount_failed = false;
    montaje.max_files = 12;
    montaje.allocation_unit_size = 16 * 1024;

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    const spi_host_device_t sd_spi_host = SD_SPI_HOST;
    host.slot = sd_spi_host;
    host.max_freq_khz = SD_FREQ_KHZ;

    spi_bus_config_t bus_config = {};
    bus_config.mosi_io_num = PIN_SD_MOSI;
    bus_config.miso_io_num = PIN_SD_MISO;
    bus_config.sclk_io_num = PIN_SD_SCLK;
    bus_config.quadwp_io_num = -1;
    bus_config.quadhd_io_num = -1;
    bus_config.max_transfer_sz = 4096;

    esp_err_t ret = spi_bus_initialize(sd_spi_host, &bus_config, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        xSemaphoreGive(s_spi3_sd_mutex);
        return ret;
    }

    ret = gpio_set_pull_mode(PIN_SD_MISO, GPIO_PULLUP_ONLY);
    if (ret == ESP_OK) ret = gpio_set_pull_mode(PIN_SD_CS, GPIO_PULLUP_ONLY);
    if (ret != ESP_OK) {
        (void)spi_bus_free(sd_spi_host);
        xSemaphoreGive(s_spi3_sd_mutex);
        return ret;
    }

    sdspi_device_config_t dispositivo = SDSPI_DEVICE_CONFIG_DEFAULT();
    dispositivo.gpio_cs = PIN_SD_CS;
    dispositivo.host_id = sd_spi_host;

    ret = esp_vfs_fat_sdspi_mount(SD_MOUNT_POINT, &host, &dispositivo,
                                  &montaje, &tarjeta_sd);
    if (ret != ESP_OK) {
        (void)spi_bus_free(sd_spi_host);
        tarjeta_sd = nullptr;
        sd_montada = false;
        xSemaphoreGive(s_spi3_sd_mutex);
        return ret;
    }

    sd_montada = true;
    xSemaphoreGive(s_spi3_sd_mutex);
    ESP_LOGI(SD_CAL_TAG, "microSD montada en %s", SD_MOUNT_POINT);
    return ESP_OK;
}

static void desmontar_sd()
{
    if (!s_spi3_sd_mutex || xSemaphoreTake(s_spi3_sd_mutex, portMAX_DELAY) != pdTRUE) return;
    if (sd_montada) (void)esp_vfs_fat_sdcard_unmount(SD_MOUNT_POINT, tarjeta_sd);
    tarjeta_sd = nullptr;
    sd_montada = false;
    (void)spi_bus_free(SD_SPI_HOST);
    xSemaphoreGive(s_spi3_sd_mutex);
}

static void master_telemetry_recv_callback(const esp_now_recv_info_t* info,
                                           const uint8_t* data, int data_len)
{
    sd_recorder_receive(info ? info->src_addr : nullptr, CABIN_MAC, data, data_len);
}

static void provide_network_status(network_status_payload_t *status)
{
    if (status == nullptr) return;
    portENTER_CRITICAL(&state_mux);
    status->roll_deg = imu_state.roll;
    status->pitch_deg = imu_state.pitch;
    status->lateral_accel_m_s2 = imu_state.ay;
    status->water_level = WATER_SENSOR_TEST_MODE ? WATER_SENSOR_TEST_LEVEL : water_level;
    if (imu_state.valid && esp_timer_get_time() - imu_state.last_update_us < NODE_SLAVE_IMU_AGE_US) status->flags |= NETWORK_FLAG_IMU_OK;
    if (WATER_IS_SIMULATED || rs485_valid) status->flags |= NETWORK_FLAG_WATER_OK;
    if (WATER_IS_SIMULATED) status->flags |= NETWORK_FLAG_WATER_SIMULATED;
    if (s_config_valid) status->flags |= NETWORK_FLAG_CONFIG_VALID;
    portEXIT_CRITICAL(&state_mux);
    if (sd_recorder_ready()) status->flags |= NETWORK_FLAG_SD_OK;
}

enum class TankModel : uint8_t {
    Solid,
    Pendulum,
};

static TankModel tank_model = TankModel::Solid;

static void esp_now_send_callback(const esp_now_send_info_t*, esp_now_send_status_t status)
{
    sd_recorder_tx_result(status == ESP_NOW_SEND_SUCCESS);
    if (s_espnow_tx_ready_sem != nullptr) {
        xSemaphoreGive(s_espnow_tx_ready_sem);
    }

    static uint32_t sent_count = 0;
    static int64_t last_failure_log_us = 0;
    ++sent_count;
    if (status == ESP_NOW_SEND_SUCCESS) {
        if ((sent_count % 20U) == 0U) {
            ESP_LOGI(TAG, "ESP-NOW: paquete transmitido por radio (%lu)", static_cast<unsigned long>(sent_count));
        }
    } else {
        const int64_t now_us = esp_timer_get_time();
        if (now_us - last_failure_log_us >= ESPNOW_ERROR_LOG_INTERVAL_US) {
            ESP_LOGW(TAG, "ESP-NOW: fallo de transmision por radio; revisar canal y configuracion");
            last_failure_log_us = now_us;
        }
    }
}

static uint16_t modbus_crc16(const uint8_t* data, size_t length)
{
    uint16_t crc = 0xffff;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1U) ? static_cast<uint16_t>((crc >> 1) ^ 0xa001U) : static_cast<uint16_t>(crc >> 1);
        }
    }
    return crc;
}

static void record_water(int64_t now, float reading, bool valid, uint8_t error)
{
    recording::WaterSample sample = {};
    portENTER_CRITICAL(&state_mux);
    sample.last_valid_us = water_last_valid_us;
    sample.last_valid_reading = water_level;
    sample.relay_on = water_relay_on;
    portEXIT_CRITICAL(&state_mux);
    sample.reading = valid ? reading : NAN;
    sample.valid = valid;
    sample.simulated = WATER_IS_SIMULATED;
    sample.fixed_full = WATER_FIXED_FULL;
    sample.error = error;
    sd_recorder_water(now, sample);
}

static void set_sensor_relay(bool enabled)
{
    const int level = enabled ? RELAY_ACTIVE_LEVEL : !RELAY_ACTIVE_LEVEL;
    if (NODE_WATER_MODE == 2 && NODE_WATER_RELAY_ENABLED) ESP_ERROR_CHECK(gpio_set_level(SENSOR_RELAY_GPIO, level));
    portENTER_CRITICAL(&state_mux);
    water_relay_on = NODE_WATER_MODE == 2 && NODE_WATER_RELAY_ENABLED && enabled;
    portEXIT_CRITICAL(&state_mux);
    record_water(esp_timer_get_time(), NAN, false, 8);
    ESP_LOGI(TAG, "Sensor de agua %s", enabled ? "ENCENDIDO" : "APAGADO");
}

static void initialize_sensor_relay()
{
    if (NODE_WATER_MODE != 2 || !NODE_WATER_RELAY_ENABLED) return;
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << (NODE_WATER_RELAY < 0 ? 0 : NODE_WATER_RELAY),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    // Preparar el nivel inactivo antes de habilitar la salida, también con relé activo en bajo.
    ESP_ERROR_CHECK(gpio_set_level(SENSOR_RELAY_GPIO, !RELAY_ACTIVE_LEVEL));
    ESP_ERROR_CHECK(gpio_config(&config));
    set_sensor_relay(false);
}

static TankModel model_for_level(float level, TankModel previous)
{
    if (previous == TankModel::Solid && level > empty_tank_value &&
        level < pendulum_upper_value) {
        return TankModel::Pendulum;
    }
    if (previous == TankModel::Pendulum &&
        level <= slosh_disable_low_value) {
        return TankModel::Solid;
    }
    if (previous == TankModel::Pendulum && level >= pendulum_upper_value) {
        return TankModel::Solid;
    }
    return (level > empty_tank_value && level < pendulum_upper_value)
               ? TankModel::Pendulum
               : TankModel::Solid;
}

extern "C" void network_apply_tank_config(const network_tank_config_payload_t *config)
{
    if (config == nullptr ||
        config->config_version != NETWORK_TANK_CONFIG_VERSION ||
        !std::isfinite(config->full_tank_value) ||
        !std::isfinite(config->semi_axis_a_m) ||
        !std::isfinite(config->semi_axis_b_m) ||
        !std::isfinite(config->tank_length_m) ||
        !std::isfinite(config->slosh_enable_pct) ||
        !std::isfinite(config->slosh_disable_low_pct) ||
        !std::isfinite(config->slosh_disable_high_pct) ||
        config->full_tank_value <= 0.0f ||
        config->semi_axis_a_m <= 0.0f ||
        config->semi_axis_b_m <= 0.0f ||
        config->tank_length_m <= 0.0f ||
        config->slosh_enable_pct < 0.0f ||
        config->slosh_enable_pct > 100.0f ||
        config->slosh_disable_low_pct < 0.0f ||
        config->slosh_disable_high_pct <= config->slosh_disable_low_pct ||
        config->slosh_disable_high_pct > 100.0f ||
        !slosh_thresholds_valid(config->slosh_enable_pct, config->slosh_disable_low_pct,
                                 config->slosh_disable_high_pct)) {
        ESP_LOGW(TAG, "Configuracion de cisterna invalida");
        return;
    }

    portENTER_CRITICAL(&state_mux);
    full_tank_value = config->full_tank_value;
    pendulum_upper_value = full_tank_value * config->slosh_disable_high_pct / 100.0f;
    empty_tank_value = full_tank_value * config->slosh_enable_pct / 100.0f;
    slosh_disable_low_pct = config->slosh_disable_low_pct;
    slosh_disable_low_value = full_tank_value * slosh_disable_low_pct / 100.0f;
    s_config_valid = true;
    if (WATER_FIXED_FULL) {
        water_level = full_tank_value;
        water_last_valid_us = esp_timer_get_time();
        rs485_valid = true;
    }
    tank_model = model_for_level(water_level, tank_model);
    portEXIT_CRITICAL(&state_mux);

    ESP_LOGI(TAG,
             "Medidas 0x2D actualizadas: full=%.2f, 75%%=%.2f, 10%%=%.2f",
             full_tank_value, pendulum_upper_value, empty_tank_value);
}

static bool read_modbus_level(float& level, uint8_t& error)
{
    error = 0;
    if (s_uart2_mutex == nullptr) { error = 1; return false; }
    if (xSemaphoreTake(s_uart2_mutex, pdMS_TO_TICKS(200)) != pdTRUE) {
        error = 2;
        return false;
    }

    const uint8_t request[] = {MODBUS_SLAVE_ADDRESS, CONFIG_CISTABLE_MODBUS_FUNCTION, static_cast<uint8_t>(MODBUS_LEVEL_REGISTER >> 8),
                                static_cast<uint8_t>(MODBUS_LEVEL_REGISTER), 0x00, 0x01};
    uint8_t request_frame[sizeof(request) + 2] = {};
    const uint16_t request_crc = modbus_crc16(request, sizeof(request));
    std::memcpy(request_frame, request, sizeof(request));
    request_frame[6] = static_cast<uint8_t>(request_crc);
    request_frame[7] = static_cast<uint8_t>(request_crc >> 8);

    uart_flush_input(RS485_UART);
    if (uart_write_bytes(RS485_UART, request_frame, sizeof(request_frame)) != sizeof(request_frame)) {
        error = 3;
        xSemaphoreGive(s_uart2_mutex);
        return false;
    }

    uint8_t frame[7] = {};
    const int64_t deadline = esp_timer_get_time() + (int64_t)CONFIG_CISTABLE_MODBUS_TIMEOUT_MS * 1000LL;
    size_t received = 0;
    while (received < sizeof(frame) && esp_timer_get_time() < deadline) {
        if (uart_read_bytes(RS485_UART, &frame[received], 1, 0) == 1) {
            ++received;
        } else {
            vTaskDelay(NODE_DELAY_TICKS(2));
        }
    }
    if (received != sizeof(frame) || frame[0] != MODBUS_SLAVE_ADDRESS || frame[1] != CONFIG_CISTABLE_MODBUS_FUNCTION || frame[2] != 0x02) {
        error = received != sizeof(frame) ? 4 : 5;
        xSemaphoreGive(s_uart2_mutex);
        return false;
    }
    const uint16_t received_crc = static_cast<uint16_t>(frame[5]) |
                                  static_cast<uint16_t>(frame[6] << 8);
    if (modbus_crc16(frame, 5) != received_crc) {
        error = 6;
        xSemaphoreGive(s_uart2_mutex);
        return false;
    }
    level = static_cast<float>((static_cast<uint16_t>(frame[3]) << 8) | frame[4]);
    xSemaphoreGive(s_uart2_mutex);
    return true;
}

static void record_rear(const IMUState& state, int64_t now, uint8_t reports)
{
    recording::RearSample sample = {};
    sample.orientation_us = state.orientation_us;
    sample.acceleration_us = state.acceleration_us;
    sample.initialized = state.initialized;
    sample.orientation_valid = state.orientation_us > 0 && now - state.orientation_us < NODE_SLAVE_IMU_AGE_US &&
        std::isfinite(state.roll) && std::isfinite(state.pitch) && std::isfinite(state.yaw);
    sample.acceleration_valid = state.acceleration_us > 0 && now - state.acceleration_us < NODE_SLAVE_IMU_AGE_US &&
        std::isfinite(state.ax) && std::isfinite(state.ay) && std::isfinite(state.az);
    sample.updated_reports = reports;
    sample.roll_deg = sample.orientation_valid ? state.roll : NAN;
    sample.pitch_deg = sample.orientation_valid ? state.pitch : NAN;
    sample.yaw_deg = sample.orientation_valid ? state.yaw : NAN;
    sample.ax = sample.acceleration_valid ? state.ax : NAN;
    sample.ay = sample.acceleration_valid ? state.ay : NAN;
    sample.az = sample.acceleration_valid ? state.az : NAN;
    sd_recorder_rear(now, sample);
}

static void update_imu(BNO08x* imu, IMUState& state)
{
    IMUState next;
    portENTER_CRITICAL(&state_mux);
    next = state;
    portEXIT_CRITICAL(&state_mux);
    if (imu == nullptr || !next.initialized) return;
    if (s_spi2_mutex == nullptr ||
        xSemaphoreTake(s_spi2_mutex, pdMS_TO_TICKS(50)) != pdTRUE) return;
    uint8_t reports = 0;
    // Driver getters may wait for their own mutex: never call them in a critical section.
    if (imu->data_available()) {
        if (imu->rpt.rv_game.has_new_data()) {
            const bno08x_euler_angle_t euler = imu->rpt.rv_game.get_euler(true);
            next.roll = euler.x;
            next.pitch = euler.y;
            next.yaw = euler.z;
            next.orientation_us = esp_timer_get_time();
            reports |= 1;
        }
        if (imu->rpt.linear_accelerometer.has_new_data()) {
            const auto acceleration = imu->rpt.linear_accelerometer.get();
            next.ax = acceleration.x;
            next.ay = acceleration.y;
            next.az = acceleration.z;
            next.acceleration_us = esp_timer_get_time();
            reports |= 2;
        }
    }
    xSemaphoreGive(s_spi2_mutex);
    const int64_t now = esp_timer_get_time();
    next.valid = next.orientation_us > 0 && next.acceleration_us > 0 &&
        now - next.orientation_us < NODE_SLAVE_IMU_AGE_US && now - next.acceleration_us < NODE_SLAVE_IMU_AGE_US &&
        std::isfinite(next.roll) && std::isfinite(next.pitch) && std::isfinite(next.yaw) &&
        std::isfinite(next.ax) && std::isfinite(next.ay) && std::isfinite(next.az);
    if (reports) next.last_update_us = now;
    portENTER_CRITICAL(&state_mux);
    state = next;
    portEXIT_CRITICAL(&state_mux);
    if (reports) record_rear(next, now, reports);
}

static void sensor_task(void*)
{
    int64_t last_heartbeat_us = 0;
    while (true) {
        update_imu(imu1, imu_state);
        portENTER_CRITICAL(&state_mux);
        const IMUState snapshot = imu_state;
        const bool valid = snapshot.valid;
        portEXIT_CRITICAL(&state_mux);
        const int64_t now = esp_timer_get_time();
        if (now - last_heartbeat_us >= 1000000) {
            record_rear(snapshot, now, 0);
            last_heartbeat_us = now;
        }
        if (valid && s_ap_data_ready_sem != nullptr) {
            xSemaphoreGive(s_ap_data_ready_sem);
        }
        vTaskDelay(NODE_DELAY_TICKS(CONFIG_CISTABLE_SLAVE_IMU_POLL_MS));
    }
}

static void rs485_task(void*)
{
    if (WATER_IS_SIMULATED) {
        while (true) {
            const int64_t now = esp_timer_get_time();
            portENTER_CRITICAL(&state_mux);
            water_level = WATER_FIXED_FULL ? full_tank_value : WATER_SENSOR_TEST_LEVEL;
            tank_model = model_for_level(water_level, tank_model);
            water_last_valid_us = now;
            rs485_valid = true;
            const float fixed_level = water_level;
            portEXIT_CRITICAL(&state_mux);
            record_water(now, fixed_level, true, 0);
            if (s_ap_data_ready_sem) xSemaphoreGive(s_ap_data_ready_sem);
            vTaskDelay(NODE_DELAY_TICKS(MODBUS_POLL_PERIOD_MS));
        }
    }
    bool stabilize = true;
    while (true) {
        if (stabilize && NODE_WATER_RELAY_ENABLED) set_sensor_relay(true);
        const TickType_t window_start = xTaskGetTickCount();
        if (stabilize && CONFIG_CISTABLE_WATER_WARMUP_MS > 0)
            vTaskDelay(NODE_DELAY_TICKS(CONFIG_CISTABLE_WATER_WARMUP_MS));

        while ((xTaskGetTickCount() - window_start) < pdMS_TO_TICKS(SENSOR_ON_TIME_MS)) {
            float level = NAN;
            uint8_t read_error = 0;
            const bool ok = WATER_SENSOR_TEST_MODE ?
                (level = WATER_SENSOR_TEST_LEVEL, true) : read_modbus_level(level, read_error);
            const int64_t read_us = esp_timer_get_time();
            bool model_changed = false;
            TankModel reported_model = tank_model;
            portENTER_CRITICAL(&state_mux);
            if (ok) {
                water_level = level;
                water_last_valid_us = read_us;
                const TankModel next_model = model_for_level(level, tank_model);
                if (next_model != tank_model) {
                    model_changed = true;
                }
                tank_model = next_model;
                reported_model = tank_model;
            }
            rs485_valid = ok;
            portEXIT_CRITICAL(&state_mux);
            record_water(read_us, level, ok, read_error);

            if (model_changed) {
                ESP_LOGI(TAG, "Modelo del tanque: %s",
                         reported_model == TankModel::Solid ? "solido" : "pendulo");
            }
            if (ok) {
                ESP_LOGI(TAG, "Nivel=%.0f (lleno=%.0f, 75%%~%.0f, 10%%~%.0f), modelo=%s",
                         level, full_tank_value, pendulum_upper_value,
                         empty_tank_value,
                         reported_model == TankModel::Solid ? "solido" : "pendulo");
            } else {
                ESP_LOGW(TAG, "No se pudo leer el sensor de agua");
            }
            if (ok && s_ap_data_ready_sem != nullptr) {
                xSemaphoreGive(s_ap_data_ready_sem);
            }
            TickType_t wait_ticks = NODE_DELAY_TICKS(MODBUS_POLL_PERIOD_MS);
            if (NODE_WATER_RELAY_ENABLED && SENSOR_OFF_TIME_MS > 0) {
                const TickType_t elapsed = xTaskGetTickCount() - window_start;
                const TickType_t window_ticks = NODE_DELAY_TICKS(SENSOR_ON_TIME_MS);
                if (elapsed >= window_ticks) break;
                const TickType_t remaining = window_ticks - elapsed;
                if (wait_ticks > remaining) wait_ticks = remaining;
            }
            vTaskDelay(wait_ticks);
        }

        if (NODE_WATER_RELAY_ENABLED && SENSOR_OFF_TIME_MS > 0) {
            set_sensor_relay(false);
            vTaskDelay(NODE_DELAY_TICKS(SENSOR_OFF_TIME_MS));
            stabilize = true;
        } else stabilize = false;
    }
}

static void esp_now_task(void*)
{
    const uint32_t boot_id = esp_random();
    uint32_t sequence = 0;
    uint32_t log_counter = 0;
    int64_t retry_after_us = 0;
    int64_t last_enqueue_error_log_us = 0;
    int64_t last_busy_log_us = 0;
    while (true) {
        RearSensorPayload packet = {};
        packet.magic=REAR_SENSOR_MAGIC; packet.version=REAR_SENSOR_VERSION;
        packet.size=sizeof(packet); packet.boot_id=boot_id; packet.sequence=sequence++;
        TankPayload &payload = packet.sample;
        portENTER_CRITICAL(&state_mux);
        payload.roll_1 = imu_state.roll;
        payload.pitch_1 = imu_state.pitch;
        payload.ay_1 = imu_state.ay;
        payload.water_level = water_level;
        const int64_t now_us = esp_timer_get_time();
        packet.sent_us=now_us; packet.orientation_us=imu_state.orientation_us;
        packet.acceleration_us=imu_state.acceleration_us; packet.ax=imu_state.ax; packet.az=imu_state.az;
        const bool imu1_ok = imu_state.valid && (now_us - imu_state.last_update_us < NODE_SLAVE_IMU_AGE_US);
        payload.sensor_status_flags = (imu1_ok ? STATUS_IMU1_OK : 0) |
                                      (rs485_valid ? STATUS_RS485_OK : 0);
        if (WATER_IS_SIMULATED) payload.sensor_status_flags |= STATUS_WATER_SIMULATED;
        if (WATER_FIXED_FULL) payload.sensor_status_flags |= STATUS_WATER_FIXED_FULL;
        portEXIT_CRITICAL(&state_mux);
        if (++log_counter % 100U == 0U) {
            ESP_LOGI(TAG,
                     "Enviando sensores: IMU[roll=%.3f, pitch=%.3f, ay=%.3f] "
                     "nivel=%.3f estado=0x%02X",
                     payload.roll_1, payload.pitch_1, payload.ay_1,
                     payload.water_level, payload.sensor_status_flags);
        }
        const int64_t send_now_us = esp_timer_get_time();
        const bool tx_slot_available = send_now_us >= retry_after_us &&
            xSemaphoreTake(s_espnow_tx_ready_sem, 0) == pdTRUE;
        if (send_now_us >= retry_after_us && tx_slot_available) {
            const esp_err_t result = esp_now_send(
                CABIN_MAC, reinterpret_cast<const uint8_t*>(&packet), sizeof(packet));
            if (result != ESP_OK) {
                sd_recorder_tx_result(false);
                xSemaphoreGive(s_espnow_tx_ready_sem);
                retry_after_us = esp_timer_get_time() + ESPNOW_RETRY_DELAY_US;
                if (send_now_us - last_enqueue_error_log_us >=
                    ESPNOW_ERROR_LOG_INTERVAL_US) {
                    if (result == ESP_ERR_ESPNOW_NO_MEM) {
                        ESP_LOGW(TAG,
                                 "ESP-NOW sin memoria TX; reintentando, heap interno libre=%u, bloque mayor=%u",
                                 static_cast<unsigned>(heap_caps_get_free_size(
                                     MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                                 static_cast<unsigned>(heap_caps_get_largest_free_block(
                                     MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
                    } else {
                        ESP_LOGW(TAG, "ESP-NOW no pudo encolar payload: %s; reintentando",
                                 esp_err_to_name(result));
                    }
                    last_enqueue_error_log_us = send_now_us;
                }
            }
        } else {
            sd_recorder_tx_skipped();
            if (send_now_us >= retry_after_us && send_now_us - last_busy_log_us >= 2000000LL) {
                ESP_LOGW(TAG, "ESP-NOW TX anterior sigue pendiente; muestras omitidas");
                last_busy_log_us = send_now_us;
            }
        }
        vTaskDelay(NODE_DELAY_TICKS(ESPNOW_SEND_INTERVAL_MS));
    }
}

static bool initialize_imu(BNO08x*& imu, const bno08x_config_t& config, const char* name)
{
    imu = new BNO08x(config);
    if (!imu->initialize()) {
        ESP_LOGE(TAG, "%s no responde; se continua con su flag en 0", name);
        return false;
    }
    const bool rv_ok = imu->rpt.rv_game.enable(REPORT_INTERVAL_US);
    const bool accel_ok = imu->rpt.linear_accelerometer.enable(REPORT_INTERVAL_US);
    const bool initialized = rv_ok && accel_ok;
    ESP_LOGI(TAG, "%s inicializada: reportes=%s", name, initialized ? "OK" : "FAIL");
    return initialized;
}

static void initialize_esp_now()
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    if (esp_netif_create_default_wifi_sta() == nullptr) ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_config));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE));
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(esp_now_send_callback));

    esp_now_peer_info_t peer = {};
    std::memcpy(peer.peer_addr, CABIN_MAC, ESP_NOW_ETH_ALEN);
    peer.channel = ESPNOW_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    ESP_ERROR_CHECK(esp_now_register_recv_cb(master_telemetry_recv_callback));
}

extern "C" void app_main(void)
{
    uint8_t startup_mac[6];
    if (esp_read_mac(startup_mac, ESP_MAC_WIFI_STA) == ESP_OK)
        ESP_LOGI(TAG, "Slave S3 MAC=" MACSTR, MAC2STR(startup_mac));
    const bool have_master_mac = node_parse_mac(NODE_MASTER_MAC_TEXT, CABIN_MAC);
    if (!node_pinout_valid() || !have_master_mac || (CABIN_MAC[0] & 1U)) {
        ESP_LOGE(TAG, "PINOUT/MAC PENDIENTE O INVALIDO: revisar menuconfig > Cistable > Pines y cableado / Radio; no se activan perifericos");
        return;
    }
    esp_err_t nvs_result = nvs_flash_init();
    if (nvs_result == ESP_ERR_NVS_NO_FREE_PAGES || nvs_result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_result);

    if (NODE_WATER_MODE == 2) {
        uart_config_t uart_config = {};
        uart_config.baud_rate = RS485_BAUD_RATE;
        uart_config.data_bits = UART_DATA_8_BITS;
        uart_config.parity = CONFIG_CISTABLE_WATER_PARITY == 1 ? UART_PARITY_EVEN :
                             CONFIG_CISTABLE_WATER_PARITY == 2 ? UART_PARITY_ODD : UART_PARITY_DISABLE;
        uart_config.stop_bits = CONFIG_CISTABLE_WATER_STOP_BITS == 2 ? UART_STOP_BITS_2 : UART_STOP_BITS_1;
        uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
        uart_config.source_clk = UART_SCLK_DEFAULT;
        ESP_ERROR_CHECK(uart_driver_install(RS485_UART, 512, 512, 0, nullptr, 0));
        ESP_ERROR_CHECK(uart_param_config(RS485_UART, &uart_config));
        ESP_ERROR_CHECK(uart_set_pin(RS485_UART, PIN_RS485_TX, PIN_RS485_RX,
                                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
        ESP_ERROR_CHECK(uart_set_mode(RS485_UART, UART_MODE_UART));
    }

    s_spi3_sd_mutex = NODE_SD_ENABLED ? xSemaphoreCreateMutex() : nullptr;
    s_espnow_tx_ready_sem = xSemaphoreCreateBinary();
    if ((NODE_SD_ENABLED && !s_spi3_sd_mutex) || !s_espnow_tx_ready_sem) {
        ESP_LOGE(TAG, "No se pudieron crear los mutex/semaforos");
        return;
    }
    xSemaphoreGive(s_espnow_tx_ready_sem);
    const esp_err_t recorder_result = NODE_SD_ENABLED ? sd_recorder_start(montar_sd, desmontar_sd) : ESP_OK;
    if (recorder_result != ESP_OK) {
        ESP_LOGE(TAG, "Registro SD no disponible: %s; se continua con sensores", esp_err_to_name(recorder_result));
    }

    if (WATER_IS_SIMULATED) {
        water_level = WATER_FIXED_FULL ? full_tank_value : WATER_SENSOR_TEST_LEVEL;
        tank_model = model_for_level(water_level, tank_model);
        water_last_valid_us = esp_timer_get_time();
        rs485_valid = true;
        record_water(water_last_valid_us, water_level, true, 0);
    }

    bno08x_config_t config1(BNO_SPI_HOST, PIN_SPI_MOSI, PIN_SPI_MISO, PIN_SPI_SCK,
                            PIN_IMU1_CS, PIN_IMU1_HINT, PIN_IMU1_RST, SPI_CLOCK_SPEED_HZ, true);
    imu_state.initialized = initialize_imu(imu1, config1, "IMU");
    initialize_esp_now();
    if (NODE_WATER_MODE == 2 && NODE_WATER_RELAY_ENABLED) initialize_sensor_relay();
    else if (NODE_WATER_MODE == 0) record_water(esp_timer_get_time(), NAN, false, 7);

    s_spi2_mutex = xSemaphoreCreateMutex();
    s_uart2_mutex = xSemaphoreCreateMutex();
    s_ap_data_ready_sem = xSemaphoreCreateBinary();
    s_ap_send_sem = s_ap_data_ready_sem;
    if (s_spi2_mutex == nullptr || s_uart2_mutex == nullptr || s_ap_data_ready_sem == nullptr) {
        ESP_LOGE(TAG, "No se pudieron crear los mutexes o el semaforo de envio");
        return;
    }

    xTaskCreate(sensor_task, "sensor_task", 8192, nullptr, 5, nullptr);
    if (NODE_WATER_MODE != 0) xTaskCreate(rs485_task, "rs485_task", 4096, nullptr, 5, nullptr);
    xTaskCreate(esp_now_task, "esp_now_task", 4096, nullptr, 4, nullptr);
    const esp_err_t network_result = network_client_start(NETWORK_NODE_SLAVE, provide_network_status);
    if (network_result != ESP_OK) {
        ESP_LOGW(TAG, "Red auxiliar no disponible: %s; sensores y ESP-NOW continuan", esp_err_to_name(network_result));
    }
    ESP_LOGI(TAG, "Nodo Tanque operativo; payload ESP-NOW=%u bytes", static_cast<unsigned>(sizeof(RearSensorPayload)));
}
