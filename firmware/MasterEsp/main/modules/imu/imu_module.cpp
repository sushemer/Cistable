#include "imu_module.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "node_board.h"
#define FRONT_IMU_SPI_HOST SPI3_HOST
#define FRONT_IMU_MOSI ((gpio_num_t)NODE_IMU_MOSI)
#define FRONT_IMU_MISO ((gpio_num_t)NODE_IMU_MISO)
#define FRONT_IMU_SCLK ((gpio_num_t)NODE_IMU_SCLK)
#define FRONT_IMU_CS ((gpio_num_t)NODE_IMU_CS)
#define FRONT_IMU_INT ((gpio_num_t)NODE_IMU_HINT)
#define FRONT_IMU_RESET ((gpio_num_t)NODE_IMU_RST)
// BNO085: PS0 = 1 y PS1 = 1, ambos conectados a VCC, para seleccionar SPI.

static const char *TAG = "IMU_FRONT"; // Identifica mensajes de este módulo en UART0.
static imu_bno085_handle_t s_front_imu;
SemaphoreHandle_t s_spi3_mutex;

// Configura la IMU frontal y solicita los tres reportes usados en esta prueba funcional.
extern "C" bool imu_module_start(void){
    if (s_spi3_mutex == NULL) s_spi3_mutex = xSemaphoreCreateMutex();
    if (s_spi3_mutex != NULL) xSemaphoreTake(s_spi3_mutex, portMAX_DELAY);
    // Asignaciones explícitas compatibles con el estándar C++ configurado en ESP-IDF.
    imu_bno085_config_t config{};
    config.spi_host = FRONT_IMU_SPI_HOST;
    config.mosi_gpio = FRONT_IMU_MOSI;
    config.miso_gpio = FRONT_IMU_MISO;
    config.sclk_gpio = FRONT_IMU_SCLK;
    config.cs_gpio = FRONT_IMU_CS;
    config.int_gpio = FRONT_IMU_INT;
    config.reset_gpio = FRONT_IMU_RESET;
    config.spi_clock_hz = CONFIG_CISTABLE_IMU_SPI_HZ;
    config.report_period_us = CONFIG_CISTABLE_MASTER_IMU_REPORT_MS * 1000U;
    config.service_period_ms = CONFIG_CISTABLE_MASTER_IMU_SERVICE_MS;
    config.install_isr_service = true;
    config.name = "imu_front";
    esp_err_t err = imu_bno085_create(&config, &s_front_imu);
    if (err == ESP_OK) err = imu_bno085_start(s_front_imu);
    if (s_spi3_mutex != NULL) xSemaphoreGive(s_spi3_mutex);
    if (err != ESP_OK) ESP_LOGE(TAG, "No se pudo iniciar el módulo BNO085: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

// Copia la última muestra del driver común; no calcula variables de volcadura.
extern "C" bool imu_module_get_sample(imu_bno085_sample_t *sample){
    if (s_spi3_mutex != NULL) xSemaphoreTake(s_spi3_mutex, portMAX_DELAY);
    bool result = imu_bno085_get_sample(s_front_imu, sample);
    if (s_spi3_mutex != NULL) xSemaphoreGive(s_spi3_mutex);
    return result;
}
