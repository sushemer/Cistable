/**
 * @file main.cpp
 * @brief Lectura, Calibración (Tare) y Algoritmo LTR con una IMU GY-BNO085 (SPI / C++) en ESP32
 * @details Este programa inicializa una IMU BNO085 por SPI en un ESP32,
 *          obtiene el cuaternión (Game Rotation Vector -> Roll/Pitch) y la aceleración lineal (Linear Acceleration -> Ay),
 *          calcula el índice de riesgo de volcadura (Load Transfer Ratio - LTR) para un camión y permite ejecutar
 *          la calibración a cero (Tare) mediante el comando serie 't'.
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

#define WATER_SENSOR_TEST_MODE 1
#define WATER_SENSOR_TEST_LEVEL 120.0f

#include <cstring>
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "master_telemetry_payload.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/uart.h"
#include "BNO08x.hpp"


#define BNO_SPI_HOST SPI2_HOST
#define PIN_SPI_MOSI GPIO_NUM_33
#define PIN_SPI_MISO GPIO_NUM_25
#define PIN_SPI_SCK GPIO_NUM_26
#define SPI_CLOCK_SPEED_HZ 3000000UL
#define PIN_IMU1_CS GPIO_NUM_32
#define PIN_IMU1_HINT GPIO_NUM_22
#define PIN_IMU1_RST GPIO_NUM_23

/*
// ESP32-S3
#define BNO_SPI_HOST SPI2_HOST
#define PIN_SPI_MOSI GPIO_NUM_3
#define PIN_SPI_MISO GPIO_NUM_16
#define PIN_SPI_SCK GPIO_NUM_15
#define SPI_CLOCK_SPEED_HZ 3000000UL
#define PIN_IMU1_CS GPIO_NUM_10
#define PIN_IMU1_HINT GPIO_NUM_11
#define PIN_IMU1_RST GPIO_NUM_12
*/

#define RS485_UART UART_NUM_2
#define PIN_RS485_TX GPIO_NUM_17
#define PIN_RS485_RX GPIO_NUM_18
#define RS485_BAUD_RATE 9600
#define MODBUS_SLAVE_ADDRESS 1
#define MODBUS_LEVEL_REGISTER 0x0004
#define SENSOR_RELAY_GPIO GPIO_NUM_4
#define RELAY_ACTIVE_LEVEL 1
#define SENSOR_ON_TIME_MS 5000U
#define SENSOR_OFF_TIME_MS 60000U
#define MODBUS_POLL_PERIOD_MS 1000U
#define FULL_TANK_VALUE 120.0f
#define PENDULUM_UPPER_VALUE (FULL_TANK_VALUE * 0.75f)
#define EMPTY_TANK_VALUE (FULL_TANK_VALUE * 0.10f)
#define REPORT_INTERVAL_US 10000UL
#define ESPNOW_SEND_INTERVAL_MS 20U
#define ESPNOW_CHANNEL 1

#define SD_SPI_HOST SPI3_HOST
#define PIN_SD_MISO GPIO_NUM_13
#define PIN_SD_MOSI GPIO_NUM_12
#define PIN_SD_SCLK GPIO_NUM_14
#define PIN_SD_CS GPIO_NUM_19

/*
// ESP32-S3
#define SD_SPI_HOST SPI3_HOST
#define PIN_SD_MISO GPIO_NUM_35
#define PIN_SD_MOSI GPIO_NUM_36
#define PIN_SD_SCLK GPIO_NUM_37
#define PIN_SD_CS GPIO_NUM_38
*/

#define SD_MOUNT_POINT "/sdcard"
#define SD_FREQ_KHZ 4000
#define SD_LOG_QUEUE_LENGTH 32U
#define SD_LOG_FLUSH_ROWS 10U
#define SD_LOG_FLUSH_INTERVAL_US 1000000LL
#define ESPNOW_RETRY_DELAY_US 100000LL
#define ESPNOW_ERROR_LOG_INTERVAL_US 1000000LL

static const char* TAG = "TANQUE";
static const char* SD_CAL_TAG = "SD_CAL";
static const uint8_t CABIN_MAC[ESP_NOW_ETH_ALEN] = {0xd4, 0x05, 0x92, 0x79, 0x3e, 0xec};
static sdmmc_card_t* tarjeta_sd = nullptr;
static bool sd_montada = false;
static QueueHandle_t sd_log_queue = nullptr;
static SemaphoreHandle_t s_spi3_sd_mutex = nullptr;
static SemaphoreHandle_t s_espnow_tx_ready_sem = nullptr;
static FILE* s_sd_csv_file = nullptr;

typedef struct __attribute__((packed)) TankPayload {
    float roll_1;
    float pitch_1;
    float ay_1;
    float water_level;
    uint8_t sensor_status_flags;
} TankPayload;

static_assert(sizeof(TankPayload) == 17U, "TankPayload must be binary-compatible with the C cabin node");

enum : uint8_t {
    STATUS_IMU1_OK = 1U << 0,
    STATUS_RS485_OK = 1U << 1,
    STATUS_WATER_SIMULATED = 1U << 2
};

struct IMUState {
    float roll = 0.0f;
    float pitch = 0.0f;
    float ay = 0.0f;
    bool initialized = false;
    bool valid = false;
    int64_t last_update_us = 0;
};

static BNO08x* imu1 = nullptr;
static IMUState imu_state;
static portMUX_TYPE state_mux = portMUX_INITIALIZER_UNLOCKED;
static float water_level = 0.0f;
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
    montaje.max_files = 5;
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

static bool configure_tijuana_timezone(void)
{
    if (setenv("TZ", "PST8PDT,M3.2.0,M11.1.0", 1) != 0) {
        ESP_LOGE(SD_CAL_TAG, "No se pudo configurar la zona horaria Tijuana");
        return false;
    }
    tzset();
    return true;
}

static int64_t days_from_civil(int year, unsigned month, unsigned day)
{
    year -= month <= 2U;
    const int era = year / 400;
    const unsigned year_of_era = static_cast<unsigned>(year - era * 400);
    const int adjusted_month = static_cast<int>(month) + (month > 2U ? -3 : 9);
    const unsigned day_of_year =
        (153U * static_cast<unsigned>(adjusted_month) + 2U) / 5U + day - 1U;
    const unsigned day_of_era = year_of_era * 365U + year_of_era / 4U -
                                year_of_era / 100U + day_of_year;
    return static_cast<int64_t>(era) * 146097LL +
           static_cast<int64_t>(day_of_era) - 719468LL;
}

static bool utc_to_tijuana(const MasterTelemetryPayload& payload, struct tm& local_time)
{
    if (payload.utc_year < 1970U || payload.utc_year > 9999U ||
        payload.utc_month < 1U || payload.utc_month > 12U ||
        payload.utc_hour > 23U || payload.utc_min > 59U ||
        payload.utc_sec > 60U) {
        return false;
    }

    static const uint8_t days_per_month[] = {
        31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U
    };
    const unsigned year = payload.utc_year;
    const unsigned month = payload.utc_month;
    const bool leap_year = (year % 4U == 0U) &&
                           ((year % 100U != 0U) || (year % 400U == 0U));
    const unsigned max_day = month == 2U && leap_year ?
                             29U : days_per_month[month - 1U];
    if (payload.utc_day < 1U || payload.utc_day > max_day) return false;

    const int64_t epoch_seconds =
        days_from_civil(static_cast<int>(year), month, payload.utc_day) * 86400LL +
        static_cast<int64_t>(payload.utc_hour) * 3600LL +
        static_cast<int64_t>(payload.utc_min) * 60LL + payload.utc_sec;
    const time_t epoch = static_cast<time_t>(epoch_seconds);
    if (static_cast<int64_t>(epoch) != epoch_seconds) return false;
    return localtime_r(&epoch, &local_time) != nullptr;
}

static bool sync_csv_file(FILE* file, const char* operation)
{
    if (fflush(file) != 0) {
        const int error = errno;
        ESP_LOGE(SD_CAL_TAG, "fflush fallo (%s): errno=%d", operation, error);
        return false;
    }
    if (fsync(fileno(file)) != 0) {
        const int error = errno;
        ESP_LOGE(SD_CAL_TAG, "fsync fallo (%s): errno=%d", operation, error);
        return false;
    }
    return true;
}

static bool open_calibration_csv(const struct tm& local_time)
{
    if (!sd_montada || s_spi3_sd_mutex == nullptr ||
        xSemaphoreTake(s_spi3_sd_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return false;
    }

    char timestamped_path[64];
    const int path_length = snprintf(
        timestamped_path, sizeof(timestamped_path),
        SD_MOUNT_POINT "/LTR_CAL_%04d%02d%02d_%02d%02d%02d.csv",
        local_time.tm_year + 1900, local_time.tm_mon + 1, local_time.tm_mday,
        local_time.tm_hour, local_time.tm_min, local_time.tm_sec);
    if (path_length < 0 || static_cast<size_t>(path_length) >= sizeof(timestamped_path)) {
        xSemaphoreGive(s_spi3_sd_mutex);
        ESP_LOGE(SD_CAL_TAG, "Nombre de archivo CSV demasiado largo");
        return false;
    }

    struct stat file_info = {};
    const char* selected_path = timestamped_path;
    if (stat(timestamped_path, &file_info) == 0) {
        selected_path = SD_MOUNT_POINT "/ltr_calibracion.csv";
        s_sd_csv_file = fopen(selected_path, "a+");
    } else if (errno == ENOENT) {
        s_sd_csv_file = fopen(timestamped_path, "w+");
    } else {
        ESP_LOGE(SD_CAL_TAG, "No se pudo consultar archivo CSV: errno=%d", errno);
        xSemaphoreGive(s_spi3_sd_mutex);
        return false;
    }
    if (s_sd_csv_file == nullptr) {
        ESP_LOGE(SD_CAL_TAG, "No se pudo abrir archivo CSV: errno=%d", errno);
        xSemaphoreGive(s_spi3_sd_mutex);
        return false;
    }

    if (fseek(s_sd_csv_file, 0, SEEK_END) != 0) {
        ESP_LOGE(SD_CAL_TAG, "No se pudo posicionar el archivo CSV");
        fclose(s_sd_csv_file);
        s_sd_csv_file = nullptr;
        xSemaphoreGive(s_spi3_sd_mutex);
        return false;
    }
    const long file_size = ftell(s_sd_csv_file);
    if (file_size < 0) {
        ESP_LOGE(SD_CAL_TAG, "No se pudo obtener el tamano del CSV");
        fclose(s_sd_csv_file);
        s_sd_csv_file = nullptr;
        xSemaphoreGive(s_spi3_sd_mutex);
        return false;
    }
    if (file_size == 0 &&
        fprintf(s_sd_csv_file,
                "Fecha_Tijuana,Hora_Tijuana,Timestamp_ms,Velocidad_kmh,LTR_Signed,"
                "LTR_Abs,LTR_Predicted,Ay_Efectiva_ms2,Roll_Avg_deg,Pitch_Avg_deg,"
                "Nivel_Agua_Pct,Riesgo_Actual,Calidad_Sensores\n") < 0) {
        ESP_LOGE(SD_CAL_TAG, "No se pudieron escribir encabezados CSV");
        fclose(s_sd_csv_file);
        s_sd_csv_file = nullptr;
        xSemaphoreGive(s_spi3_sd_mutex);
        return false;
    }
    if (!sync_csv_file(s_sd_csv_file, "encabezado")) {
        fclose(s_sd_csv_file);
        s_sd_csv_file = nullptr;
        xSemaphoreGive(s_spi3_sd_mutex);
        return false;
    }
    xSemaphoreGive(s_spi3_sd_mutex);
    ESP_LOGI(SD_CAL_TAG, "Registro CSV iniciado: %s", selected_path);
    return true;
}

static const char* risk_state_name(uint8_t state)
{
    switch (state) {
        case MASTER_RISK_GREEN: return "VERDE";
        case MASTER_RISK_YELLOW: return "AMARILLO";
        case MASTER_RISK_RED: return "ROJO";
        default: return "DESCONOCIDO";
    }
}

static bool write_calibration_row(const MasterTelemetryPayload& payload,
                                  const struct tm& local_time,
                                  uint32_t& rows_since_flush,
                                  int64_t& last_flush_us)
{
    if (s_spi3_sd_mutex == nullptr ||
        xSemaphoreTake(s_spi3_sd_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGE(SD_CAL_TAG, "No se pudo adquirir el mutex SPI3/SD");
        return false;
    }
    if (s_sd_csv_file == nullptr) {
        xSemaphoreGive(s_spi3_sd_mutex);
        return false;
    }

    const int written = fprintf(
        s_sd_csv_file,
        "%04d-%02d-%02d,%02d:%02d:%02d,%llu,%.2f,%.3f,%.3f,%.3f,"
        "%.2f,%.2f,%.2f,%.1f,%s,0x%02X\n",
        local_time.tm_year + 1900, local_time.tm_mon + 1, local_time.tm_mday,
        local_time.tm_hour, local_time.tm_min, local_time.tm_sec,
        static_cast<unsigned long long>(esp_timer_get_time() / 1000),
        payload.speed_kmh, payload.ltr_signed, payload.ltr_abs,
        payload.ltr_predicted, payload.ay_effective_ms2,
        payload.roll_avg_deg, payload.pitch_avg_deg, payload.water_level_pct,
        risk_state_name(payload.current_risk_state),
        static_cast<unsigned>(payload.sensor_quality));
    if (written < 0) {
        ESP_LOGE(SD_CAL_TAG, "Fallo al escribir fila CSV");
        xSemaphoreGive(s_spi3_sd_mutex);
        return false;
    }

    ++rows_since_flush;
    const int64_t now_us = esp_timer_get_time();
    if (rows_since_flush >= SD_LOG_FLUSH_ROWS ||
        now_us - last_flush_us >= SD_LOG_FLUSH_INTERVAL_US) {
        if (!sync_csv_file(s_sd_csv_file, "filas CSV")) {
            xSemaphoreGive(s_spi3_sd_mutex);
            return false;
        }
        rows_since_flush = 0;
        last_flush_us = now_us;
    }
    xSemaphoreGive(s_spi3_sd_mutex);
    return true;
}

static void master_telemetry_recv_callback(const esp_now_recv_info_t*,
                                           const uint8_t* data,
                                           int data_len)
{
    if (data == nullptr || data_len != sizeof(MasterTelemetryPayload) ||
        sd_log_queue == nullptr) {
        return;
    }
    MasterTelemetryPayload payload = {};
    memcpy(&payload, data, sizeof(payload));
    if (payload.magic != MASTER_TELEMETRY_MAGIC) return;
    if (xQueueSend(sd_log_queue, &payload, 0) != pdTRUE) {
        static uint32_t dropped_count = 0;
        ++dropped_count;
        if ((dropped_count % 10U) == 1U) {
            ESP_LOGW(SD_CAL_TAG, "Cola SD llena; muestras descartadas=%lu",
                     static_cast<unsigned long>(dropped_count));
        }
    }
}

static void sd_logger_task(void*)
{
    uint32_t rows_since_flush = 0;
    int64_t last_flush_us = esp_timer_get_time();
    int64_t last_wait_log_us = 0;
    bool csv_ready = false;

    while (true) {
        if (!sd_montada) {
            vTaskDelay(pdMS_TO_TICKS(5000));
            const esp_err_t ret = montar_sd();
            if (ret != ESP_OK) {
                ESP_LOGE(SD_CAL_TAG, "Fallo al montar microSD: %s",
                         esp_err_to_name(ret));
            }
            continue;
        }

        MasterTelemetryPayload payload = {};
        if (xQueueReceive(sd_log_queue, &payload, pdMS_TO_TICKS(1000)) != pdTRUE ||
            payload.magic != MASTER_TELEMETRY_MAGIC ||
            payload.gps_time_valid != 1U) {
            const int64_t now_us = esp_timer_get_time();
            if (!csv_ready && now_us - last_wait_log_us >= 5000000LL) {
                ESP_LOGI(SD_CAL_TAG,
                         "Esperando sincronizacion de hora GPS desde MasterEsp...");
                last_wait_log_us = now_us;
            }
            continue;
        }

        struct tm local_time = {};
        if (!utc_to_tijuana(payload, local_time)) {
            ESP_LOGW(SD_CAL_TAG, "Se descarta telemetria con fecha/hora UTC invalida");
            continue;
        }
        if (!csv_ready) {
            if (!open_calibration_csv(local_time)) continue;
            csv_ready = true;
            last_flush_us = esp_timer_get_time();
        }
        (void)write_calibration_row(payload, local_time,
                                    rows_since_flush, last_flush_us);
    }
}

static void provide_network_status(network_status_payload_t *status)
{
    if (status == nullptr) return;
    portENTER_CRITICAL(&state_mux);
    status->roll_deg = imu_state.roll;
    status->pitch_deg = imu_state.pitch;
    status->lateral_accel_m_s2 = imu_state.ay;
    status->water_level = WATER_SENSOR_TEST_MODE ? WATER_SENSOR_TEST_LEVEL : water_level;
    if (imu_state.valid) status->flags |= NETWORK_FLAG_IMU_OK;
    if (WATER_SENSOR_TEST_MODE || rs485_valid) status->flags |= NETWORK_FLAG_WATER_OK;
    if (WATER_SENSOR_TEST_MODE) status->flags |= NETWORK_FLAG_WATER_SIMULATED;
    if (s_config_valid) status->flags |= NETWORK_FLAG_CONFIG_VALID;
    portEXIT_CRITICAL(&state_mux);
}

enum class TankModel : uint8_t {
    Solid,
    Pendulum,
};

static TankModel tank_model = TankModel::Solid;

static void esp_now_send_callback(const esp_now_send_info_t*, esp_now_send_status_t status)
{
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

static void set_sensor_relay(bool enabled)
{
    const int level = enabled ? RELAY_ACTIVE_LEVEL : !RELAY_ACTIVE_LEVEL;
    ESP_ERROR_CHECK(gpio_set_level(SENSOR_RELAY_GPIO, level));
    ESP_LOGI(TAG, "Sensor de agua %s", enabled ? "ENCENDIDO" : "APAGADO");
}

static void initialize_sensor_relay()
{
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << SENSOR_RELAY_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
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
        config->slosh_disable_high_pct > 100.0f) {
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
    tank_model = model_for_level(water_level, tank_model);
    portEXIT_CRITICAL(&state_mux);

    ESP_LOGI(TAG,
             "Medidas 0x2D actualizadas: full=%.2f, 75%%=%.2f, 10%%=%.2f",
             full_tank_value, pendulum_upper_value, empty_tank_value);
}

static bool read_modbus_level(float& level)
{
    if (s_uart2_mutex == nullptr) {
        return false;
    }
    if (xSemaphoreTake(s_uart2_mutex, pdMS_TO_TICKS(200)) != pdTRUE) {
        return false;
    }

    const uint8_t request[] = {MODBUS_SLAVE_ADDRESS, 0x03, static_cast<uint8_t>(MODBUS_LEVEL_REGISTER >> 8),
                                static_cast<uint8_t>(MODBUS_LEVEL_REGISTER), 0x00, 0x01};
    uint8_t request_frame[sizeof(request) + 2] = {};
    const uint16_t request_crc = modbus_crc16(request, sizeof(request));
    std::memcpy(request_frame, request, sizeof(request));
    request_frame[6] = static_cast<uint8_t>(request_crc);
    request_frame[7] = static_cast<uint8_t>(request_crc >> 8);

    uart_flush_input(RS485_UART);
    if (uart_write_bytes(RS485_UART, request_frame, sizeof(request_frame)) != sizeof(request_frame)) {
        xSemaphoreGive(s_uart2_mutex);
        return false;
    }

    uint8_t frame[7] = {};
    const int64_t deadline = esp_timer_get_time() + 120000;
    size_t received = 0;
    while (received < sizeof(frame) && esp_timer_get_time() < deadline) {
        if (uart_read_bytes(RS485_UART, &frame[received], 1, 0) == 1) {
            ++received;
        } else {
            vTaskDelay(pdMS_TO_TICKS(2));
        }
    }
    if (received != sizeof(frame) || frame[0] != MODBUS_SLAVE_ADDRESS || frame[1] != 0x03 || frame[2] != 0x02) {
        xSemaphoreGive(s_uart2_mutex);
        return false;
    }
    const uint16_t received_crc = static_cast<uint16_t>(frame[5]) |
                                  static_cast<uint16_t>(frame[6] << 8);
    if (modbus_crc16(frame, 5) != received_crc) {
        xSemaphoreGive(s_uart2_mutex);
        return false;
    }
    level = static_cast<float>((static_cast<uint16_t>(frame[3]) << 8) | frame[4]);
    xSemaphoreGive(s_uart2_mutex);
    return true;
}

static void update_imu(BNO08x* imu, IMUState& state)
{
    if (imu == nullptr || !state.initialized) {
        return;
    }
    bool got_data = false;
    if (s_spi2_mutex == nullptr ||
        xSemaphoreTake(s_spi2_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return;
    }
    if (imu->data_available()) {
        portENTER_CRITICAL(&state_mux);
        if (imu->rpt.rv_game.has_new_data()) {
            const bno08x_euler_angle_t euler = imu->rpt.rv_game.get_euler(true);
            state.roll = euler.x;
            state.pitch = euler.y;
            got_data = true;
        }
        if (imu->rpt.linear_accelerometer.has_new_data()) {
            state.ay = imu->rpt.linear_accelerometer.get().y;
            got_data = true;
        }
        if (got_data) {
            state.valid = true;
            state.last_update_us = esp_timer_get_time();
        }
        portEXIT_CRITICAL(&state_mux);
    }
    xSemaphoreGive(s_spi2_mutex);
}

static void sensor_task(void*)
{
    while (true) {
        update_imu(imu1, imu_state);
        portENTER_CRITICAL(&state_mux);
        const bool valid = imu_state.valid;
        portEXIT_CRITICAL(&state_mux);
        if (valid && s_ap_data_ready_sem != nullptr) {
            xSemaphoreGive(s_ap_data_ready_sem);
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static void rs485_task(void*)
{
    while (true) {
        set_sensor_relay(true);
        const TickType_t window_start = xTaskGetTickCount();

        while ((xTaskGetTickCount() - window_start) < pdMS_TO_TICKS(SENSOR_ON_TIME_MS)) {
            float level = 0.0f;
            const bool ok = WATER_SENSOR_TEST_MODE ?
                (level = WATER_SENSOR_TEST_LEVEL, true) : read_modbus_level(level);
            bool model_changed = false;
            TankModel reported_model = tank_model;
            portENTER_CRITICAL(&state_mux);
            if (ok) {
                water_level = level;
                const TankModel next_model = model_for_level(level, tank_model);
                if (next_model != tank_model) {
                    model_changed = true;
                }
                tank_model = next_model;
                reported_model = tank_model;
            }
            rs485_valid = ok;
            portEXIT_CRITICAL(&state_mux);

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
            vTaskDelay(pdMS_TO_TICKS(MODBUS_POLL_PERIOD_MS));
        }

        set_sensor_relay(false);
        vTaskDelay(pdMS_TO_TICKS(SENSOR_OFF_TIME_MS));
    }
}

static void esp_now_task(void*)
{
    uint32_t log_counter = 0;
    int64_t retry_after_us = 0;
    int64_t last_enqueue_error_log_us = 0;
    int64_t last_busy_log_us = 0;
    while (true) {
        TankPayload payload = {};
        portENTER_CRITICAL(&state_mux);
        payload.roll_1 = imu_state.roll;
        payload.pitch_1 = imu_state.pitch;
        payload.ay_1 = imu_state.ay;
        payload.water_level = water_level;
        const int64_t now_us = esp_timer_get_time();
        const bool imu1_ok = imu_state.valid && (now_us - imu_state.last_update_us < 500000);
        payload.sensor_status_flags = (imu1_ok ? STATUS_IMU1_OK : 0) |
                                      (rs485_valid ? STATUS_RS485_OK : 0);
        if (WATER_SENSOR_TEST_MODE) {
            payload.sensor_status_flags |= STATUS_WATER_SIMULATED;
        }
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
                CABIN_MAC, reinterpret_cast<const uint8_t*>(&payload), sizeof(payload));
            if (result != ESP_OK) {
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
        } else if (send_now_us >= retry_after_us &&
                   send_now_us - last_busy_log_us >= 2000000LL) {
            ESP_LOGW(TAG, "ESP-NOW TX anterior sigue pendiente; muestras omitidas");
            last_busy_log_us = send_now_us;
        }
        vTaskDelay(pdMS_TO_TICKS(ESPNOW_SEND_INTERVAL_MS));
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
    esp_netif_t *sta_netif = esp_netif_create_default_wifi_sta();
    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_config));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    if (sta_netif != nullptr) {
        esp_err_t dhcp_result = esp_netif_dhcpc_start(sta_netif);
        if (dhcp_result != ESP_OK && dhcp_result != ESP_ERR_INVALID_STATE) {
            ESP_ERROR_CHECK(dhcp_result);
        }
    }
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
    esp_err_t nvs_result = nvs_flash_init();
    if (nvs_result == ESP_ERR_NVS_NO_FREE_PAGES || nvs_result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_result);
    if (!configure_tijuana_timezone()) return;

    uart_config_t uart_config = {};
    uart_config.baud_rate = RS485_BAUD_RATE;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity = UART_PARITY_DISABLE;
    uart_config.stop_bits = UART_STOP_BITS_1;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_config.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(RS485_UART, 512, 512, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(RS485_UART, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(RS485_UART, PIN_RS485_TX, PIN_RS485_RX,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_set_mode(RS485_UART, UART_MODE_UART));

    s_spi3_sd_mutex = xSemaphoreCreateMutex();
    sd_log_queue = xQueueCreate(SD_LOG_QUEUE_LENGTH, sizeof(MasterTelemetryPayload));
    s_espnow_tx_ready_sem = xSemaphoreCreateBinary();
    if (s_spi3_sd_mutex == nullptr || sd_log_queue == nullptr ||
        s_espnow_tx_ready_sem == nullptr) {
        ESP_LOGE(SD_CAL_TAG, "No se pudieron crear mutex/colas de SD y ESP-NOW");
        return;
    }
    xSemaphoreGive(s_espnow_tx_ready_sem);
    const esp_err_t sd_result = montar_sd();
    if (sd_result != ESP_OK) {
        ESP_LOGE(SD_CAL_TAG, "Fallo al montar microSD al inicio: %s",
                 esp_err_to_name(sd_result));
    }
    if (xTaskCreate(sd_logger_task, "sd_logger_task", 4096, nullptr, 2, nullptr) != pdPASS) {
        ESP_LOGE(SD_CAL_TAG, "No se pudo crear sd_logger_task");
        return;
    }

    bno08x_config_t config1(BNO_SPI_HOST, PIN_SPI_MOSI, PIN_SPI_MISO, PIN_SPI_SCK,
                            PIN_IMU1_CS, PIN_IMU1_HINT, PIN_IMU1_RST, SPI_CLOCK_SPEED_HZ, true);
    imu_state.initialized = initialize_imu(imu1, config1, "IMU");
    initialize_esp_now();
    initialize_sensor_relay();

    s_spi2_mutex = xSemaphoreCreateMutex();
    s_uart2_mutex = xSemaphoreCreateMutex();
    s_ap_data_ready_sem = xSemaphoreCreateBinary();
    s_ap_send_sem = s_ap_data_ready_sem;
    if (s_spi2_mutex == nullptr || s_uart2_mutex == nullptr || s_ap_data_ready_sem == nullptr) {
        ESP_LOGE(TAG, "No se pudieron crear los mutexes o el semaforo de envio");
        return;
    }

    xTaskCreate(sensor_task, "sensor_task", 8192, nullptr, 5, nullptr);
    xTaskCreate(rs485_task, "rs485_task", 4096, nullptr, 5, nullptr);
    xTaskCreate(esp_now_task, "esp_now_task", 4096, nullptr, 4, nullptr);
    ESP_ERROR_CHECK(network_client_start(NETWORK_NODE_SLAVE, provide_network_status));
    ESP_LOGI(TAG, "Nodo Tanque operativo; payload ESP-NOW=%u bytes", static_cast<unsigned>(sizeof(TankPayload)));
}
