#include "field_espnow.h"
#include "board_spi_pins.h"
#include "tank_payload.h"
#include "master_telemetry_payload.h"
#include "diagnostic_payload.h"
#include "serial_monitor.h"
#include "startup_calibration.h"
#include "calibration_payload.h"
#include "risk_status.h"
#include "cisterna_parameters.h"
#include "slosh_policy.h"
#include "esp_random.h"
#include "modules/display/display_module.h"
#include "modules/imu/imu_module.h"
#include "modules/gps/gps_module.h"
#include "modules/gps/gps_imu_fusion.h"
#include "modules/ltr/ltr_module.h"
#include "modules/pendulum/pendulum_module.h"
#include "network_client.h"
#include <math.h>
#include <stdbool.h>
#include <inttypes.h>
#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define ESPNOW_CHANNEL CONFIG_CISTABLE_RADIO_CHANNEL
#define GRAVITY_M_S2 9.80665f
#define VEHICLE_TRACK_M (CISTERNA_SELECTED_TRACK_MM / 1000.0f)
#define VEHICLE_WHEELBASE_M (CISTERNA_SELECTED_WHEELBASE_MM / 1000.0f)
#define VEHICLE_GROSS_MASS_KG ((float)CISTERNA_SELECTED_VEHICLE_MASS_KG)
#define CG_HEIGHT_EMPTY_M (CISTERNA_SELECTED_CG_EMPTY_MM / 1000.0f)
#define CG_HEIGHT_FULL_M (CISTERNA_SELECTED_CG_FULL_MM / 1000.0f)
#define WATER_TANK_SEMI_AXIS_A_M (CISTERNA_SELECTED_TANK_WIDTH_MM / 2000.0f)
#define WATER_TANK_SEMI_AXIS_B_M (CISTERNA_SELECTED_TANK_HEIGHT_MM / 2000.0f)
#define WATER_TANK_LENGTH_M (CISTERNA_SELECTED_TANK_LENGTH_MM / 1000.0f)
#define WATER_LIQUID_DENSITY_KG_M3 ((float)CONFIG_CISTERNA_LIQUID_DENSITY_KG_M3)
#define DAMPING_RATIO_LAT (CONFIG_CISTERNA_DAMPING_LAT_PERMILLE / 1000.0f)
#define DAMPING_RATIO_LONG (CONFIG_CISTERNA_DAMPING_LONG_PERMILLE / 1000.0f)
#define WATER_TANK_LENGTH_CM (CISTERNA_SELECTED_TANK_LENGTH_MM / 10.0f)
#define WATER_TANK_WIDTH_CM (CISTERNA_SELECTED_TANK_WIDTH_MM / 10.0f)
#define WATER_TANK_HEIGHT_CM (CISTERNA_SELECTED_TANK_HEIGHT_MM / 10.0f)
#define WATER_SENSOR_FULL_SCALE (CONFIG_CISTABLE_WATER_FULL_CENTI / 100.0f)
#define WATER_LEVEL_OVERRIDE (-1)
#ifndef NODE_ASSUME_FULL_TANK
#define NODE_ASSUME_FULL_TANK 1
#endif
#define PENDULUM_MIN_WATER_PERCENT ((float)CONFIG_CISTERNA_SLOSH_ENTER_PERCENT)
#define PENDULUM_MAX_WATER_PERCENT ((float)CONFIG_CISTERNA_SLOSH_LEAVE_HIGH_PERCENT)
#define PENDULUM_LENGTH_M (CONFIG_CISTERNA_PENDULUM_LAT_MM / 1000.0f)
#define PENDULUM_LONG_LENGTH_M (CONFIG_CISTERNA_PENDULUM_LONG_MM / 1000.0f)
#define PENDULUM_DAMPING (CONFIG_CISTERNA_PENDULUM_DAMPING_PERMILLE / 1000.0f)
#define SENSOR_TIMEOUT_US (INT64_C(1000) * CONFIG_CISTERNA_SENSOR_TIMEOUT_MS)
#define STATIC_RISK_LTR_THRESHOLD CISTERNA_LTR_WARNING
#define FRONT_TARE_SAMPLE_COUNT CONFIG_CISTERNA_CAL_FRONT_SAMPLES
#define REAR_TARE_SAMPLE_COUNT CONFIG_CISTERNA_CAL_REAR_SAMPLES
#define PITCH_DEADBAND_DEG (CONFIG_CISTERNA_PITCH_DEADBAND_DECIDEG / 10.0f)
#define STATIC_PITCH_RISK_THRESHOLD_DEG (CONFIG_CISTERNA_PITCH_WARNING_DECIDEG / 10.0f)
#define PITCH_LTR_WARNING_THRESHOLD (CONFIG_CISTERNA_PITCH_LTR_WARNING_PERMILLE / 1000.0f)
#define CRITICAL_LTR_THRESHOLD CISTERNA_LTR_CRITICAL
#define STATIC_RISK_ROLL_THRESHOLD_DEG (CONFIG_CISTERNA_ROLL_WARNING_DECIDEG / 10.0f)
#define REFERENCE_TURN_RADIUS_M (CONFIG_CISTERNA_REFERENCE_RADIUS_MM / 1000.0f)
#define ROLL_PREDICTION_HORIZON_S (CONFIG_CISTERNA_PREDICTION_MS / 1000.0f)
#define DEG_TO_RAD 0.01745329251994329577f
#define SLAVE_RX_WAIT_MS 10U
#define SENSOR_TASK_PERIOD_MS CONFIG_CISTABLE_MASTER_SENSOR_MS
#define MASTER_TELEMETRY_INTERVAL_US ((int64_t)CONFIG_CISTABLE_MASTER_TELEMETRY_MS * 1000LL)
#define MASTER_ESPNOW_RETRY_DELAY_US 100000LL
#define MASTER_ESPNOW_ERROR_LOG_INTERVAL_US 1000000LL
#define LCD_STARTUP_DELAY_MS CONFIG_CISTABLE_MASTER_LCD_STARTUP_MS

static const char *TAG = "MASTER";
static TankPayload s_rear_data;
static RearSensorPayload s_rear_wire;
static bool s_rear_source_seen, s_rear_timestamped;
static uint32_t s_tare_epoch;
static imu_bno085_sample_t s_front_imu;
static display_telemetry_t s_telemetry;
static gps_imu_fusion_result_t s_gps_imu_fusion = {
    .gps_speed_kmh = NAN,
    .corrected_speed_kmh = NAN,
    .speed_delta_kmh = NAN,
    .acceleration_norm_m_s2 = NAN,
    .state = "GPS_SIN_DATOS",
};
static ltr_result_t s_imu1_ltr;
static ltr_result_t s_imu2_ltr;
static pendulum_state_t s_water_pendulum_state;
static pendulum_state_t s_long_pendulum_state;
static int64_t s_last_pendulum_step_us;
static bool s_water_pendulum_active;
static bool s_pendulum_error_reported;
static bool s_ltr_limit_error_reported;
static bool s_ltr_degraded;
static bank_estimator_t s_bank_estimator;
static bool s_config_valid;
static bool s_long_wave_risk;
static float s_semi_axis_a_m = WATER_TANK_SEMI_AXIS_A_M;
static float s_semi_axis_b_m = WATER_TANK_SEMI_AXIS_B_M;
static float s_tank_length_m = WATER_TANK_LENGTH_M;
static float s_liquid_density_kg_m3 = WATER_LIQUID_DENSITY_KG_M3;
static float s_damping_ratio_lat = DAMPING_RATIO_LAT;
static float s_damping_ratio_long = DAMPING_RATIO_LONG;
static float s_slosh_enable_pct = PENDULUM_MIN_WATER_PERCENT;
static float s_slosh_disable_low_pct = CONFIG_CISTERNA_SLOSH_LEAVE_LOW_PERCENT;
static float s_slosh_disable_high_pct = PENDULUM_MAX_WATER_PERCENT;
static float s_front_roll_offset_deg;
static float s_front_pitch_offset_deg;
static float s_rear_roll_offset_deg;
static float s_rear_pitch_offset_deg;
static startup_calibration_t s_front_calibration;
static startup_calibration_t s_rear_calibration;
static bool s_front_tare_complete;
static bool s_rear_tare_complete;
static uint32_t s_diagnostic_boot_id;
static uint32_t s_diagnostic_sequence;
static SemaphoreHandle_t s_data_mutex;
static int64_t s_last_rx_us;
static int64_t s_last_imu_sample_us;
static int64_t s_last_serial_diagnostic_us,s_last_serial_calibration_us;
static int64_t s_last_telemetry_tx_us;
static int64_t s_last_calibration_tx_us;
static int64_t s_master_tx_retry_after_us;
static uint8_t s_slave_peer_mac[ESP_NOW_ETH_ALEN];
static bool s_slave_peer_ready;
static uint8_t s_expected_slave_mac[ESP_NOW_ETH_ALEN];
static bool s_slave_mac_fixed;
static volatile bool s_imu_ready;
static volatile bool s_espnow_ready;
static volatile bool s_display_ready;
static bool s_sd_ready;
static SemaphoreHandle_t s_master_espnow_tx_ready_sem;
SemaphoreHandle_t s_ap_send_sem;
static float s_vehicle_track_m = VEHICLE_TRACK_M;
static float s_vehicle_wheelbase_m = VEHICLE_WHEELBASE_M;
static float s_vehicle_mass_kg = VEHICLE_GROSS_MASS_KG;
static bool s_assume_full_tank = NODE_ASSUME_FULL_TANK != 0;
static float s_cg_height_empty_m = CG_HEIGHT_EMPTY_M;
static float s_cg_height_full_m = CG_HEIGHT_FULL_M;
static float s_full_tank_value = WATER_SENSOR_FULL_SCALE;
static float s_tank_length_cm = WATER_TANK_LENGTH_CM;
static float s_tank_width_cm = WATER_TANK_WIDTH_CM;
static float s_tank_height_cm = WATER_TANK_HEIGHT_CM;
static bool s_vehicle_nvs_ready;
static bool s_saved_vehicle_valid;
static uint8_t s_saved_vehicle_model;

static void master_espnow_send_callback(const esp_now_send_info_t *tx_info,
                                        esp_now_send_status_t status);

static bool get_telemetry_speed(const gps_module_snapshot_t *gps,
                                float *speed_kmh)
{
    if (speed_kmh == NULL) return false;
    const bool speed_valid = gps != NULL && gps->speed_valid &&
                             gps->validation.usable_for_speed;
    *speed_kmh = speed_valid ? gps->displayed_speed_kmh : NAN;
    return speed_valid;
}

static void provide_network_status(network_status_payload_t *status)
{
    if (status == NULL) return;
    if (!s_data_mutex || xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(10)) != pdTRUE) return;
    status->risk_level = s_front_tare_complete && s_rear_tare_complete ?
                         s_telemetry.risk_state : NETWORK_RISK_UNKNOWN;
    status->roll_deg = s_telemetry.roll_deg;
    status->pitch_deg = s_telemetry.pitch_deg;
    status->lateral_accel_m_s2 = s_telemetry.lateral_accel_m_s2;
    status->gps_speed_kmh = s_telemetry.speed_kmh;
    status->water_level = s_telemetry.water_level_cm;
    status->ltr = s_telemetry.ltr;
    status->ltr_static = s_telemetry.ltr_static;
    status->ltr_dynamic = s_telemetry.ltr_dynamic;
    status->bank_angle_deg = s_telemetry.bank_angle_deg;
    status->suspension_roll_deg = s_telemetry.suspension_roll_deg;
    if (s_telemetry.imu_local_ok) status->flags |= NETWORK_FLAG_IMU_OK;
    if (s_telemetry.gps_fix_valid) status->flags |= NETWORK_FLAG_GPS_OK;
    if (s_telemetry.water_ok) status->flags |= NETWORK_FLAG_WATER_OK;
    if (s_assume_full_tank || WATER_LEVEL_OVERRIDE >= 0) status->flags |= NETWORK_FLAG_WATER_SIMULATED;
    if (s_config_valid) status->flags |= NETWORK_FLAG_CONFIG_VALID;
    if (s_ltr_degraded) status->flags |= NETWORK_FLAG_LTR_DEGRADED;
    if (s_long_wave_risk) status->flags |= NETWORK_FLAG_LONG_WAVE_RISK;
    if (s_sd_ready) status->flags |= NETWORK_FLAG_SD_OK;
    if (s_rear_data.sensor_status_flags & STATUS_WATER_SIMULATED) {
        status->flags |= NETWORK_FLAG_WATER_SIMULATED;
    }
    xSemaphoreGive(s_data_mutex);
}

/* Mismos límites físicos que menuconfig, también para perfiles recibidos por red. */
static const char *tank_profile_error(const network_tank_config_payload_t *config)
{
    if (config == NULL) return "paquete ausente";
    if (config->config_version != NETWORK_TANK_CONFIG_VERSION) return "version";
#define CHECK_PROFILE_RANGE(field, low, high) \
    if (!isfinite(config->field) || config->field < (low) || config->field > (high)) return #field
    CHECK_PROFILE_RANGE(vehicle_track_m, 0.5f, 6.0f);
    CHECK_PROFILE_RANGE(semi_axis_a_m, 0.05f, 10.0f);
    CHECK_PROFILE_RANGE(semi_axis_b_m, 0.05f, 10.0f);
    CHECK_PROFILE_RANGE(tank_length_m, 0.1f, 30.0f);
    CHECK_PROFILE_RANGE(cg_height_empty_m, 0.1f, 10.0f);
    CHECK_PROFILE_RANGE(cg_height_full_m, 0.1f, 10.0f);
    CHECK_PROFILE_RANGE(liquid_density_kg_m3, 1.0f, 3000.0f);
    CHECK_PROFILE_RANGE(damping_ratio_lat, 0.0f, 1.0f);
    CHECK_PROFILE_RANGE(damping_ratio_long, 0.0f, 1.0f);
    CHECK_PROFILE_RANGE(slosh_enable_pct, 0.0f, 99.0f);
    CHECK_PROFILE_RANGE(slosh_disable_low_pct, 0.0f, 99.0f);
    CHECK_PROFILE_RANGE(slosh_disable_high_pct, 1.0f, 100.0f);
#undef CHECK_PROFILE_RANGE
    if (config->cg_height_full_m < config->cg_height_empty_m) return "CG lleno < CG vacio";
    if (!isfinite(config->full_tank_value) || config->full_tank_value <= 0.0f) return "full_tank_value";
    if (!slosh_thresholds_valid(config->slosh_enable_pct, config->slosh_disable_low_pct,
                                config->slosh_disable_high_pct)) return "umbrales de oleaje";
    return NULL;
}

/* Llamar con s_data_mutex adquirido cuando las tareas ya están en ejecución. */
static void apply_tank_config_locked(const network_tank_config_payload_t *config)
{
    s_vehicle_track_m = config->vehicle_track_m;
    s_cg_height_empty_m = config->cg_height_empty_m;
    s_cg_height_full_m = config->cg_height_full_m;
    s_full_tank_value = config->full_tank_value;
    s_semi_axis_a_m = config->semi_axis_a_m;
    s_semi_axis_b_m = config->semi_axis_b_m;
    s_tank_length_m = config->tank_length_m;
    s_liquid_density_kg_m3 = config->liquid_density_kg_m3;
    s_damping_ratio_lat = config->damping_ratio_lat;
    s_damping_ratio_long = config->damping_ratio_long;
    s_slosh_enable_pct = config->slosh_enable_pct;
    s_slosh_disable_low_pct = config->slosh_disable_low_pct;
    s_slosh_disable_high_pct = config->slosh_disable_high_pct;
    s_tank_length_cm = s_tank_length_m * 100.0f;
    s_tank_width_cm = s_semi_axis_a_m * 200.0f;
    s_tank_height_cm = s_semi_axis_b_m * 200.0f;
    s_config_valid = true;
    s_water_pendulum_state = (pendulum_state_t){0};
    s_long_pendulum_state = (pendulum_state_t){0};
    s_water_pendulum_active = false;
    s_last_pendulum_step_us = 0;
    s_bank_estimator = (bank_estimator_t){0};
    s_telemetry.config_valid = true;
    s_telemetry.risk_state = MASTER_RISK_UNKNOWN;
}

void network_apply_tank_config(const network_tank_config_payload_t *config)
{
    const char *error = tank_profile_error(config);
    if (error != NULL) {
        ESP_LOGW(TAG, "Configuracion del tanque rechazada (%s); se conserva el perfil anterior", error);
        return;
    }
    if (s_data_mutex != NULL && xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGW(TAG, "No se pudo aplicar la configuracion dinamica del tanque");
        return;
    }
    apply_tank_config_locked(config);
    if (s_data_mutex != NULL) xSemaphoreGive(s_data_mutex);
    ESP_LOGI(TAG, "Tanque actualizado: track=%.2f emptyCG=%.2f fullCG=%.2f full=%0.2f",
             s_vehicle_track_m, s_cg_height_empty_m, s_cg_height_full_m, s_full_tank_value);
}

static bool vehicle_storage_init(void)
{
    if (s_vehicle_nvs_ready) return true;
    const esp_err_t error = nvs_flash_init();
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "NVS del modelo no disponible: %s", esp_err_to_name(error));
        return false;
    }
    s_vehicle_nvs_ready = true;
    return true;
}

static bool load_vehicle_selection(uint8_t *model)
{
    if (model == NULL || !vehicle_storage_init()) return false;
    nvs_handle_t handle;
    esp_err_t error = nvs_open("cistable", NVS_READONLY, &handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) return false;
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "No se pudo leer el modelo guardado: %s", esp_err_to_name(error));
        return false;
    }
    uint8_t stored = 0;
    error = nvs_get_u8(handle, "vehicle", &stored);
    nvs_close(handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) return false;
    if (error != ESP_OK || stored > 1U) {
        ESP_LOGW(TAG, "Seleccion NVS invalida (%s, valor=%u); se usa menuconfig",
                 esp_err_to_name(error), (unsigned)stored);
        return false;
    }
    s_saved_vehicle_model = stored;
    s_saved_vehicle_valid = true;
    *model = stored;
    return true;
}

/* Se ejecuta después de liberar el mutex de sensores, solo al seleccionar modelo. */
static bool save_vehicle_selection(uint8_t model)
{
    if (model > 1U) return false;
    if (s_saved_vehicle_valid && s_saved_vehicle_model == model) return true;
    if (!vehicle_storage_init()) {
        ESP_LOGW(TAG, "Modelo aplicado solo en RAM; no se pudo guardar en NVS");
        return false;
    }
    nvs_handle_t handle;
    esp_err_t error = nvs_open("cistable", NVS_READWRITE, &handle);
    if (error == ESP_OK) {
        error = nvs_set_u8(handle, "vehicle", model);
        if (error == ESP_OK) error = nvs_commit(handle);
        nvs_close(handle);
    }
    if (error != ESP_OK) {
        ESP_LOGW(TAG, "Modelo aplicado solo en RAM; no se pudo guardar: %s", esp_err_to_name(error));
        return false;
    }
    s_saved_vehicle_model = model;
    s_saved_vehicle_valid = true;
    ESP_LOGI(TAG, "Modelo guardado en NVS: %s", model == 0U ? "pequeno" : "grande");
    return true;
}

/* Los dos perfiles se aplican completos, incluida masa y distancia entre ejes. */
static bool apply_local_vehicle_profile(unsigned model, bool persist)
{
    if (model > 1U) return false;
    const bool large = model == 1U;
#define VEHICLE_VALUE(field) (large ? CONFIG_CISTERNA_LARGE_##field : CONFIG_CISTERNA_##field)
    const float wheelbase_m = VEHICLE_VALUE(WHEELBASE_MM) / 1000.0f;
    const float mass_kg = (float)VEHICLE_VALUE(VEHICLE_MASS_KG);
    const network_tank_config_payload_t profile = {
        .config_version = NETWORK_TANK_CONFIG_VERSION,
        .vehicle_track_m = VEHICLE_VALUE(TRACK_MM) / 1000.0f,
        .semi_axis_a_m = VEHICLE_VALUE(TANK_WIDTH_MM) / 2000.0f,
        .semi_axis_b_m = VEHICLE_VALUE(TANK_HEIGHT_MM) / 2000.0f,
        .tank_length_m = VEHICLE_VALUE(TANK_LENGTH_MM) / 1000.0f,
        .cg_height_empty_m = VEHICLE_VALUE(CG_EMPTY_MM) / 1000.0f,
        .cg_height_full_m = VEHICLE_VALUE(CG_FULL_MM) / 1000.0f,
        .full_tank_value = WATER_SENSOR_FULL_SCALE,
        .liquid_density_kg_m3 = WATER_LIQUID_DENSITY_KG_M3,
        .damping_ratio_lat = DAMPING_RATIO_LAT,
        .damping_ratio_long = DAMPING_RATIO_LONG,
        .slosh_enable_pct = PENDULUM_MIN_WATER_PERCENT,
        .slosh_disable_low_pct = CONFIG_CISTERNA_SLOSH_LEAVE_LOW_PERCENT,
        .slosh_disable_high_pct = PENDULUM_MAX_WATER_PERCENT,
    };
#undef VEHICLE_VALUE
    const char *error = tank_profile_error(&profile);
    if (error != NULL || wheelbase_m < 1.0f || wheelbase_m > 20.0f ||
        mass_kg < 100.0f || mass_kg > 100000.0f) {
        ESP_LOGW(TAG, "Perfil %s incompleto/invalido (%s); se conserva el anterior",
                 large ? "grande" : "pequeno", error != NULL ? error : "masa/distancia entre ejes");
        return false;
    }
    if (s_data_mutex != NULL && xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return false;
    if (s_telemetry.speed_valid && isfinite(s_telemetry.speed_kmh) &&
        s_telemetry.speed_kmh > CISTERNA_CAL_MOVING_KMH) {
        if (s_data_mutex != NULL) xSemaphoreGive(s_data_mutex);
        ESP_LOGW(TAG, "Cambio de vehiculo rechazado: el GPS indica movimiento");
        return false;
    }
    apply_tank_config_locked(&profile);
    s_vehicle_wheelbase_m = wheelbase_m;
    s_vehicle_mass_kg = mass_kg;
    s_telemetry.vehicle_profile = (uint8_t)model;
    if (s_data_mutex != NULL) xSemaphoreGive(s_data_mutex);
    ESP_LOGI(TAG, "Perfil aplicado: %s; via=%.2f m, ejes=%.2f m, masa=%.0f kg",
             large ? "grande (aproximado para pruebas)" : "pequeno",
             profile.vehicle_track_m, wheelbase_m, mass_kg);
    if (persist) (void)save_vehicle_selection((uint8_t)model);
    return true;
}

bool telemetry_select_vehicle_profile(unsigned model)
{
    return apply_local_vehicle_profile(model, true);
}

unsigned telemetry_vehicle_profile(void)
{
    if (s_data_mutex == NULL) return s_telemetry.vehicle_profile;
    unsigned model = CISTERNA_SELECTED_VEHICLE;
    if (xSemaphoreTake(s_data_mutex, portMAX_DELAY) == pdTRUE) {
        model = s_telemetry.vehicle_profile;
        xSemaphoreGive(s_data_mutex);
    }
    return model;
}

static bool initialize_local_tank_profile(void)
{
    s_config_valid = false;
    uint8_t stored = 0;
    if (load_vehicle_selection(&stored)) {
        if (apply_local_vehicle_profile(stored, false)) {
            ESP_LOGI(TAG, "Modelo restaurado desde NVS: %s", stored == 0U ? "pequeno" : "grande");
            return true;
        }
        ESP_LOGW(TAG, "Perfil guardado no utilizable; se usa el predeterminado de menuconfig");
    }
    return apply_local_vehicle_profile(CISTERNA_SELECTED_VEHICLE, false);
}

static void network_init_task(void *arg)
{
    (void)arg;
    while (!s_espnow_ready) vTaskDelay(pdMS_TO_TICKS(100));
    while (network_client_start(NETWORK_NODE_MASTER, provide_network_status) != ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    vTaskDelete(NULL);
}

void telemetry_tare_sensors(void)
{
    const bool mutex_available = s_data_mutex != NULL;
    if (mutex_available && xSemaphoreTake(s_data_mutex, portMAX_DELAY) != pdTRUE) {
        ESP_LOGE(TAG, "Unable to lock sensor data for tare reset");
        return;
    }

    if (s_telemetry.gps_fix_valid && isfinite(s_telemetry.speed_kmh) &&
        s_telemetry.speed_kmh > CISTERNA_CAL_MOVING_KMH) {
        if (mutex_available) xSemaphoreGive(s_data_mutex);
        ESP_LOGW(TAG, "Tare rechazado: GPS indica movimiento. Detener y nivelar antes de repetir la referencia");
        return;
    }
    ++s_tare_epoch;
    s_front_roll_offset_deg = 0.0f;
    s_front_pitch_offset_deg = 0.0f;
    s_rear_roll_offset_deg = 0.0f;
    s_rear_pitch_offset_deg = 0.0f;
    s_front_calibration = (startup_calibration_t){0};
    s_rear_calibration = (startup_calibration_t){0};
    s_front_tare_complete = false;
    s_rear_tare_complete = false;
    s_bank_estimator = (bank_estimator_t){0};
    s_water_pendulum_state = (pendulum_state_t){0};
    s_long_pendulum_state = (pendulum_state_t){0};
    s_water_pendulum_active = false;
    s_last_pendulum_step_us = 0;
    s_telemetry.front_calibration = DIAG_CAL_WAITING;
    s_telemetry.rear_calibration = DIAG_CAL_WAITING;
    s_telemetry.risk_state = MASTER_RISK_UNKNOWN;

    if (mutex_available) xSemaphoreGive(s_data_mutex);
    ESP_LOGI(TAG, "Tare reiniciado: %u ms estables y al menos %u muestras frontales / %u traseras",
             (unsigned)CONFIG_CISTERNA_CAL_WINDOW_MS, FRONT_TARE_SAMPLE_COUNT, REAR_TARE_SAMPLE_COUNT);
}

static void calibrate_front_mounting_offset(const imu_bno085_sample_t *sample,
                                            bool gps_valid, float gps_speed)
{
    if (s_front_tare_complete || !sample) return;
    const int64_t now = esp_timer_get_time();
    const bool usable = sample->online && sample->has_orientation &&
        sample->has_linear_acceleration && sample->has_gyro &&
        sample->orientation_time_us > 0 && sample->acceleration_time_us > 0 && sample->gyro_time_us > 0 &&
        now >= sample->orientation_time_us && now >= sample->acceleration_time_us && now >= sample->gyro_time_us &&
        now-sample->orientation_time_us <= NODE_MASTER_IMU_AGE_US && now-sample->acceleration_time_us <= NODE_MASTER_IMU_AGE_US &&
        now-sample->gyro_time_us <= NODE_MASTER_IMU_AGE_US;
    const int64_t paired_us = sample->orientation_time_us < sample->acceleration_time_us ? sample->orientation_time_us : sample->acceleration_time_us;
    const int64_t sample_us = paired_us < sample->gyro_time_us ? paired_us : sample->gyro_time_us;
    const float ax = sample->linear_accel_m_s2[0], ay = sample->linear_accel_m_s2[1], az = sample->linear_accel_m_s2[2];
    const float gx = sample->gyro_rad_s[0], gy = sample->gyro_rad_s[1], gz = sample->gyro_rad_s[2];
    if (startup_calibration_push(&s_front_calibration,
        usable ? sample_us : 0, sample->roll_deg, sample->pitch_deg,
        sqrtf(ax*ax + ay*ay + az*az), true, sqrtf(gx*gx + gy*gy + gz*gz),
        gps_valid, gps_speed, FRONT_TARE_SAMPLE_COUNT)) {
        s_front_roll_offset_deg = s_front_calibration.roll_offset;
        s_front_pitch_offset_deg = s_front_calibration.pitch_offset;
        s_front_tare_complete = true;
        ESP_LOGI(TAG, "Tare frontal listo tras %u ms estables: roll=%.2f pitch=%.2f",
                 (unsigned)CONFIG_CISTERNA_CAL_WINDOW_MS, s_front_roll_offset_deg, s_front_pitch_offset_deg);
    }
}

static void calibrate_rear_mounting_offset(const TankPayload *sample, int64_t now,
                                           bool gps_valid, float gps_speed)
{
    if (s_rear_tare_complete || !sample) return;
    const bool usable = s_rear_timestamped && (sample->sensor_status_flags & STATUS_IMU2_OK) != 0 &&
                        now > 0 && rear_sensor_fresh(&s_rear_wire,esp_timer_get_time()-now);
    const int64_t paired_us = s_rear_wire.orientation_us < s_rear_wire.acceleration_us ?
        s_rear_wire.orientation_us : s_rear_wire.acceleration_us;
    const float ax=s_rear_wire.ax, ay=sample->ay_1, az=s_rear_wire.az;
    if (startup_calibration_push(&s_rear_calibration, usable ? paired_us : 0,
        sample->roll_1, sample->pitch_1, sqrtf(ax*ax+ay*ay+az*az), false, 0.0f,
        gps_valid, gps_speed, REAR_TARE_SAMPLE_COUNT)) {
        s_rear_roll_offset_deg = s_rear_calibration.roll_offset;
        s_rear_pitch_offset_deg = s_rear_calibration.pitch_offset;
        s_rear_tare_complete = true;
        ESP_LOGI(TAG, "Tare trasero listo tras %u ms estables: roll=%.2f pitch=%.2f",
                 (unsigned)CONFIG_CISTERNA_CAL_WINDOW_MS, s_rear_roll_offset_deg, s_rear_pitch_offset_deg);
    }
}

static uint8_t calibration_stage(const startup_calibration_t *state, bool fresh)
{
    return state->ready ? DIAG_CAL_READY : fresh && state->samples ?
           DIAG_CAL_COLLECTING : DIAG_CAL_WAITING;
}

/* Called with s_data_mutex held. Duplicates never refresh the age or tare count. */
static bool accept_rear_sample(const uint8_t *data, size_t length, int64_t received_us)
{
    if (!data || received_us<=0) return false;
    RearSensorPayload packet = {0};
    const bool timestamped = rear_sensor_decode(data,length,&packet);
    TankPayload sample = {0};
    if (timestamped) {
        if (s_rear_source_seen && packet.boot_id==s_rear_wire.boot_id &&
            (int32_t)(packet.sequence-s_rear_wire.sequence)<=0) return false;
        /* El cero de montaje pertenece al Master y se conserva si el Slave reinicia.
           Una ventana inicial todavía incompleta debe empezar con el nuevo reloj. */
        if (s_rear_source_seen && packet.boot_id!=s_rear_wire.boot_id && !s_rear_tare_complete)
            s_rear_calibration = (startup_calibration_t){0};
        s_rear_wire=packet; s_rear_source_seen=true; sample=packet.sample;
    } else if (length==sizeof(TankPayload)) {
        memcpy(&sample,data,sizeof(sample));
        if (!s_rear_tare_complete) s_rear_calibration=(startup_calibration_t){0};
    } else return false;
    s_rear_timestamped=timestamped; s_rear_data=sample; s_last_rx_us=received_us;
    return true;
}


#if CONFIG_CISTERNA_CAL_CONSOLE_ENABLED
static void calibration_console_task(void *arg)
{
    (void)arg;
    char line[16];size_t used=0;bool overflow=false;
    ESP_LOGI(TAG,"Comando t + Enter: repetir referencia de montaje, detenido y sobre piso nivelado; no calibra dimensiones del tanque");
    while (true) {
        const int command=getchar();
        if(command==EOF)clearerr(stdin);
        else if(command=='\n'||command=='\r'){
            line[used]='\0';
            if(!overflow && startup_tare_command(line))telemetry_tare_sensors();
            else if(used||overflow)ESP_LOGW(TAG,"Comando no reconocido; usar solo t + Enter para repetir referencia");
            used=0;overflow=false;
        }else if(used+1<sizeof(line))line[used++]=(char)command;
        else overflow=true;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
#endif

static void display_init_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "Waiting %u ms before LCD startup", (unsigned)LCD_STARTUP_DELAY_MS);
    vTaskDelay(pdMS_TO_TICKS(LCD_STARTUP_DELAY_MS));
    ESP_LOGI(TAG, "Starting LCD/LVGL");
    display_module_start();
    s_display_ready = true;
    ESP_LOGI(TAG, "LCD/LVGL initialization returned");
    vTaskDelete(NULL);
}

static void imu_init_task(void *arg)
{
    (void)arg;
    while (!imu_module_start()) {
        ESP_LOGW(TAG, "IMU no disponible; reintento en 5 segundos");
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
    s_imu_ready = true;
    vTaskDelete(NULL);
}

static void espnow_init_task(void *arg)
{
    (void)arg;
    while (field_espnow_init(ESPNOW_CHANNEL) != ESP_OK) {
        ESP_LOGW(TAG, "ESP-NOW no disponible; reintento en 5 segundos");
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
    ESP_ERROR_CHECK(esp_now_register_send_cb(master_espnow_send_callback));
    s_espnow_ready = true;
    uint8_t mac[FIELD_MAC_LENGTH];
    if (field_espnow_get_mac(mac) == ESP_OK) {
        ESP_LOGI(TAG, "Sistema de advertencia listo; MAC=" MACSTR, MAC2STR(mac));
    }
    vTaskDelete(NULL);
}

static void master_espnow_send_callback(const esp_now_send_info_t *tx_info,
                                        esp_now_send_status_t status)
{
    (void)tx_info;
    if (s_master_espnow_tx_ready_sem != NULL) {
        xSemaphoreGive(s_master_espnow_tx_ready_sem);
    }
    if (status != ESP_NOW_SEND_SUCCESS) {
        static int64_t last_failure_log_us;
        const int64_t now_us = esp_timer_get_time();
        if (now_us - last_failure_log_us >= MASTER_ESPNOW_ERROR_LOG_INTERVAL_US) {
            ESP_LOGW(TAG, "Fallo de transmision ESP-NOW hacia Slave");
            last_failure_log_us = now_us;
        }
    }
}

static bool register_slave_peer(const uint8_t mac[ESP_NOW_ETH_ALEN])
{
    if (mac == NULL || (mac[0] & 0x01U) != 0U) return false;
    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, mac, ESP_NOW_ETH_ALEN);
    peer.channel = ESPNOW_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    const esp_err_t err = esp_now_add_peer(&peer);
    if (err != ESP_OK && err != ESP_ERR_ESPNOW_EXIST) {
        ESP_LOGE(TAG, "No se pudo registrar peer Slave ESP-NOW: %s",
                 esp_err_to_name(err));
        return false;
    }
    memcpy(s_slave_peer_mac, mac, ESP_NOW_ETH_ALEN);
    s_slave_peer_ready = true;
    ESP_LOGI(TAG, "Peer Slave registrado: " MACSTR, MAC2STR(mac));
    return true;
}

static float clampf_local(float value, float minimum, float maximum)
{
    return fminf(fmaxf(value, minimum), maximum);
}

static float water_liters(float level_cm)
{
    const float level = clampf_local(level_cm, 0.0f, s_tank_height_cm);
    const float semi_width = s_tank_width_cm / 2.0f;
    const float semi_height = s_tank_height_cm / 2.0f;
    const float normalized_height = clampf_local((level - semi_height) / semi_height,
                                                  -1.0f, 1.0f);
    const float area_cm2 = semi_width * semi_height *
        (asinf(normalized_height) + 1.57079632679489661923f +
         normalized_height * sqrtf(fmaxf(0.0f, 1.0f -
                                           normalized_height * normalized_height)));
    return fmaxf(0.0f, area_cm2 * s_tank_length_cm / 1000.0f);
}

static bool imu_reading_fresh(int64_t now_us, int64_t sample_us)
{
    return sample_us > 0 && now_us >= sample_us && now_us - sample_us <= NODE_MASTER_IMU_AGE_US;
}

static void calculate_telemetry(int64_t now_us, float speed_kmh, bool speed_valid)
{
    /* Última barrera: una bandera errónea no convierte valores inválidos en datos completos. */
    speed_valid = speed_valid && isfinite(speed_kmh) && speed_kmh >= 0.0f &&
                  speed_kmh <= CONFIG_CISTERNA_GPS_SPEED_MAX_KMH;
    const bool rear_online = s_last_rx_us > 0 && now_us - s_last_rx_us <= SENSOR_TIMEOUT_US;
    const bool remote_fresh = s_rear_timestamped ? rear_sensor_fresh(&s_rear_wire,now_us-s_last_rx_us) :
        now_us>=s_last_rx_us && now_us-s_last_rx_us<=NODE_MASTER_IMU_AGE_US;
    const bool remote_ok = rear_online && remote_fresh &&
                           (s_rear_data.sensor_status_flags & STATUS_IMU2_OK) &&
                           isfinite(s_rear_data.roll_1) && isfinite(s_rear_data.ay_1);
    const bool local_ok = s_front_imu.online && imu_reading_fresh(now_us, s_front_imu.sample_time_us) &&
                          s_front_imu.has_orientation && imu_reading_fresh(now_us, s_front_imu.orientation_time_us) &&
                          isfinite(s_front_imu.roll_deg) && isfinite(s_front_imu.pitch_deg) &&
                          isfinite(s_front_imu.yaw_deg);
    const bool local_pitch_ok = local_ok && isfinite(s_front_imu.pitch_deg);
    const bool local_accel_ok = local_ok && s_front_imu.has_linear_acceleration &&
                               imu_reading_fresh(now_us, s_front_imu.acceleration_time_us) &&
                               isfinite(s_front_imu.linear_accel_m_s2[0]) &&
                               isfinite(s_front_imu.linear_accel_m_s2[1]) &&
                               isfinite(s_front_imu.linear_accel_m_s2[2]);
    const bool local_gyro_ok = local_ok && s_front_imu.has_gyro &&
                              imu_reading_fresh(now_us, s_front_imu.gyro_time_us) &&
                              isfinite(s_front_imu.gyro_rad_s[0]) && isfinite(s_front_imu.gyro_rad_s[1]) &&
                              isfinite(s_front_imu.gyro_rad_s[2]);
    const float front_ay = local_accel_ok &&
        isfinite(s_front_imu.linear_accel_m_s2[1]) ?
        s_front_imu.linear_accel_m_s2[1] : 0.0f;
    const float front_ax = local_accel_ok &&
        isfinite(s_front_imu.linear_accel_m_s2[0]) ?
        s_front_imu.linear_accel_m_s2[0] : 0.0f;
    const float rear_ay = remote_ok ? s_rear_data.ay_1 : 0.0f;
    const float front_roll = local_ok ?
        s_front_imu.roll_deg - s_front_roll_offset_deg : 0.0f;
    const float rear_roll = remote_ok ?
        s_rear_data.roll_1 - s_rear_roll_offset_deg : 0.0f;
    float roll = 0.0f, ay = 0.0f;
    unsigned count = 0;
    if (local_ok) { roll += front_roll; ay += front_ay; ++count; }
    if (remote_ok) { roll += rear_roll; ay += rear_ay; ++count; }
    if (count > 0) { roll /= (float)count; ay /= (float)count; }

    const bool use_water_override = WATER_LEVEL_OVERRIDE >= 0;
    const bool slave_water_ok = rear_online &&
        (s_rear_data.sensor_status_flags & STATUS_RS485_OK) &&
        isfinite(s_rear_data.water_level);
    const bool water_ok = s_assume_full_tank || use_water_override || slave_water_ok;
    const bool fixed_full_water = s_assume_full_tank || (slave_water_ok &&
        (s_rear_data.sensor_status_flags & STATUS_WATER_SIMULATED) &&
        (s_rear_data.sensor_status_flags & STATUS_WATER_FIXED_FULL));
    const float sensor_level = use_water_override ?
        (float)WATER_LEVEL_OVERRIDE :
        (fixed_full_water ? s_full_tank_value : slave_water_ok ?
            clampf_local(s_rear_data.water_level, 0.0f, s_full_tank_value) : 0.0f);
    const float level = s_tank_height_cm * sensor_level / s_full_tank_value;
    const float tank_capacity_liters = water_liters(s_tank_height_cm);
    const float water_volume_liters = water_liters(level);
    const float water_percent = tank_capacity_liters > 0.0f ?
        100.0f * water_volume_liters / tank_capacity_liters : 0.0f;
    const float cg_height = s_cg_height_empty_m +
        (s_cg_height_full_m - s_cg_height_empty_m) * water_percent / 100.0f;

    float risk_roll = roll;
    if (local_ok && fabsf(front_roll) > fabsf(risk_roll)) {
        risk_roll = front_roll;
    }
    if (remote_ok && fabsf(rear_roll) > fabsf(risk_roll)) {
        risk_roll = rear_roll;
    }

    const bool remote_pitch_ok = remote_ok && isfinite(s_rear_data.pitch_1);
    const float front_pitch = local_pitch_ok ?
        s_front_imu.pitch_deg - s_front_pitch_offset_deg : 0.0f;
    const float rear_pitch = remote_pitch_ok ?
        s_rear_data.pitch_1 - s_rear_pitch_offset_deg : 0.0f;
    const float fused_pitch =
        local_pitch_ok && remote_pitch_ok ? (front_pitch + rear_pitch) * 0.5f :
        local_pitch_ok ? front_pitch : remote_pitch_ok ? rear_pitch : 0.0f;
    float measured_pitch = front_pitch;
    if (remote_pitch_ok && fabsf(rear_pitch) > fabsf(measured_pitch)) {
        measured_pitch = rear_pitch;
    }
    const float risk_pitch = copysignf(
        fmaxf(fabsf(measured_pitch) - PITCH_DEADBAND_DEG, 0.0f), measured_pitch);

    float local_risk_accel = front_ay;
    if (speed_valid && local_gyro_ok && isfinite(speed_kmh) &&
        isfinite(s_front_imu.gyro_rad_s[2])) {
        const float turn_lateral_accel = (speed_kmh / 3.6f) * s_front_imu.gyro_rad_s[2];
        if (fabsf(turn_lateral_accel) > fabsf(local_risk_accel)) {
            local_risk_accel = turn_lateral_accel;
        }
    }
    const float base_risk_lateral_accel =
        fabsf(local_risk_accel) > fabsf(rear_ay) ? local_risk_accel : rear_ay;

    const bool pendulum_active = s_front_tare_complete && s_rear_tare_complete && water_ok &&
        water_percent >= s_slosh_enable_pct &&
        water_percent < s_slosh_disable_high_pct &&
        !(s_water_pendulum_active &&
          water_percent <= s_slosh_disable_low_pct);
    if (pendulum_active != s_water_pendulum_active) {
        ESP_LOGI(TAG, "Tank dynamics: %s at %.1f%% fill",
                 pendulum_active ? "PENDULUM" : "SOLID", water_percent);
    }
    float effective_cg_height = cg_height;
    float slosh_ay = 0.0f;
    float long_slosh_ax = 0.0f;
    float water_mass_kg = water_volume_liters *
                          s_liquid_density_kg_m3 / 1000.0f;
    trammel_params_t trammel = {0};
    if (pendulum_active) {
        const float fill_ratio = water_percent / 100.0f;
        (void)pendulum_compute_trammel_params(fill_ratio, s_semi_axis_a_m,
                                               s_semi_axis_b_m, water_mass_kg,
                                               &trammel);
    }
    if (pendulum_active) {
        if (!s_water_pendulum_active) {
            s_water_pendulum_state = (pendulum_state_t){0};
            s_long_pendulum_state = (pendulum_state_t){0};
            s_last_pendulum_step_us = now_us;
        }
        float dt_s = s_last_pendulum_step_us > 0 ?
            (float)(now_us - s_last_pendulum_step_us) / 1000000.0f : 0.005f;
        dt_s = clampf_local(dt_s, 0.001f, 0.02f);
        s_last_pendulum_step_us = now_us;
        const float lateral_length = trammel.is_valid ?
            trammel.bp_m : PENDULUM_LENGTH_M;
        const float lateral_mass = trammel.is_valid ?
            trammel.mp_kg : water_mass_kg;
        const float lateral_inertia = trammel.is_valid ?
            lateral_mass * lateral_length * lateral_length :
            water_mass_kg * PENDULUM_LENGTH_M * PENDULUM_LENGTH_M;
        const float lateral_damping = trammel.is_valid ?
            2.0f * s_damping_ratio_lat * trammel.omega_n_rad_s :
            PENDULUM_DAMPING;
        const pendulum_model_t model = {
            .mass_kg = lateral_mass,
            .pivot_to_cg_m = lateral_length,
            .gravity_m_s2 = GRAVITY_M_S2,
            .damping_coefficient = lateral_damping,
        };
        const float inertia_about_pivot = lateral_inertia;
        if (lateral_mass > 0.0f) {
            if (!pendulum_simulate_vehicle_step(&model, &s_water_pendulum_state,
                                                inertia_about_pivot,
                                                risk_roll * 0.01745329251994329577f,
                                                base_risk_lateral_accel, dt_s)) {
                if (!s_pendulum_error_reported) {
                    ESP_LOGE(TAG, "Pendulum simulation step failed; resetting fluid state");
                    s_pendulum_error_reported = true;
                }
                s_water_pendulum_state = (pendulum_state_t){0};
            } else {
                s_pendulum_error_reported = false;
                float pendulum_bob_accel = 0.0f;
                if (pendulum_lateral_acceleration(&model, &s_water_pendulum_state,
                                                  inertia_about_pivot,
                                                  risk_roll * 0.01745329251994329577f,
                                                  base_risk_lateral_accel,
                                                  &pendulum_bob_accel)) {
                    slosh_ay = pendulum_bob_accel *
                               (water_mass_kg / s_vehicle_mass_kg);
                } else if (!s_pendulum_error_reported) {
                    ESP_LOGE(TAG, "Pendulum slosh acceleration calculation failed");
                    s_pendulum_error_reported = true;
                }
            }
            const float tank_ratio = s_semi_axis_b_m > 0.0f ?
                s_tank_length_m / (2.0f * s_semi_axis_a_m) : 0.0f;
            s_long_wave_risk = isfinite(tank_ratio) && tank_ratio > 2.5f;
            const float long_length = (tank_ratio <= 2.5f && isfinite(tank_ratio) &&
                                       tank_ratio > 0.0f) ?
                s_tank_length_m / 2.0f : PENDULUM_LONG_LENGTH_M;
            const pendulum_model_t long_model = {
                .mass_kg = lateral_mass,
                .pivot_to_cg_m = long_length,
                .gravity_m_s2 = GRAVITY_M_S2,
                .damping_coefficient =
                    2.0f * s_damping_ratio_long *
                    sqrtf(fmaxf(GRAVITY_M_S2 / fmaxf(long_length, 0.001f), 0.0f)),
            };
            const float long_inertia_about_pivot = lateral_mass *
                long_length * long_length;
            if (!pendulum_simulate_vehicle_step(&long_model, &s_long_pendulum_state,
                                                long_inertia_about_pivot,
                                                risk_pitch * DEG_TO_RAD,
                                                front_ax, dt_s)) {
                if (!s_pendulum_error_reported) {
                    ESP_LOGE(TAG, "Longitudinal pendulum simulation step failed; resetting fluid state");
                    s_pendulum_error_reported = true;
                }
                s_long_pendulum_state = (pendulum_state_t){0};
            } else {
                float pendulum_bob_ax = 0.0f;
                if (pendulum_lateral_acceleration(&long_model, &s_long_pendulum_state,
                                                  long_inertia_about_pivot,
                                                  risk_pitch * DEG_TO_RAD, front_ax,
                                                  &pendulum_bob_ax)) {
                    long_slosh_ax = pendulum_bob_ax *
                                    (water_mass_kg / s_vehicle_mass_kg);
                } else if (!s_pendulum_error_reported) {
                    ESP_LOGE(TAG, "Longitudinal pendulum slosh calculation failed");
                    s_pendulum_error_reported = true;
                }
            }
            effective_cg_height += water_percent / 100.0f * PENDULUM_LENGTH_M *
                                   fabsf(sinf(s_water_pendulum_state.angle_rad));
        }
    } else {
        s_water_pendulum_state = (pendulum_state_t){0};
        s_long_pendulum_state = (pendulum_state_t){0};
        s_last_pendulum_step_us = now_us;
    }
    s_water_pendulum_active = pendulum_active;
    const float risk_lateral_accel = base_risk_lateral_accel + slosh_ay;

    float dt_bank_s = s_last_pendulum_step_us > 0 ?
        (float)(now_us - s_last_pendulum_step_us) / 1000000.0f : 0.010f;
    dt_bank_s = clampf_local(dt_bank_s, 0.001f, 0.020f);
    const float yaw_rate_rps = local_gyro_ok &&
        isfinite(s_front_imu.gyro_rad_s[2]) ?
        s_front_imu.gyro_rad_s[2] : 0.0f;
    const float vx_mps = (speed_valid && isfinite(speed_kmh) &&
                          speed_kmh >= 0.0f) ? speed_kmh / 3.6f : 0.0f;
    (void)ltr_estimate_bank_angle(vx_mps, yaw_rate_rps,
                                  base_risk_lateral_accel,
                                  speed_valid && local_accel_ok && local_gyro_ok, dt_bank_s,
                                  &s_bank_estimator);
    const float bank_angle_deg = s_bank_estimator.bank_angle_rad * 57.29577951308232f;
    const float suspension_roll_deg = risk_roll - bank_angle_deg;

    /* Signed LTR model from the specification. Linear acceleration already
       excludes gravity, so do not subtract g from ay a second time. */
    const ltr_config_t ltr_config = {
        .cg_height_m = effective_cg_height,
        .track_width_m = s_vehicle_track_m,
        .gravity_m_s2 = GRAVITY_M_S2,
        .minimum_value = -1.0f,
        .maximum_value = 1.0f,
    };
    float ltr = 0.0f;
    s_imu1_ltr = (ltr_result_t){0};
    s_imu2_ltr = (ltr_result_t){0};
    if (local_ok) {
        (void)ltr_calculate(&ltr_config, front_roll,
                            local_risk_accel + slosh_ay, &s_imu1_ltr);
        if (s_imu1_ltr.valid) ltr = s_imu1_ltr.value;
    }
    if (remote_ok) {
        (void)ltr_calculate(&ltr_config, rear_roll,
                            rear_ay + slosh_ay, &s_imu2_ltr);
        if (s_imu2_ltr.valid && fabsf(s_imu2_ltr.value) > fabsf(ltr)) {
            ltr = s_imu2_ltr.value;
        }
    }

    ltr_result_t dynamic_ltr_result = {0};
    s_ltr_degraded = false;
    if (pendulum_active && trammel.is_valid) {
        const float roll_rad = risk_roll * DEG_TO_RAD;
        const float effective_accel = risk_lateral_accel * cosf(roll_rad) +
                                      GRAVITY_M_S2 * sinf(roll_rad);
        const float total_mass_kg = s_vehicle_mass_kg + trammel.mf_kg;
        const float chassis_moment = total_mass_kg * effective_accel *
                                     effective_cg_height;
        const float ry = trammel.ap_m *
                         sinf(s_water_pendulum_state.angle_rad);
        const float rz = trammel.bp_m *
                         cosf(s_water_pendulum_state.angle_rad);
        const float fy = trammel.mp_kg * slosh_ay;
        const float fz = trammel.mp_kg * GRAVITY_M_S2;
        const float slosh_moment = rz * fy - ry * fz;
        s_ltr_degraded = !ltr_calculate_dynamic(
            &ltr_config, risk_roll, risk_lateral_accel,
            chassis_moment, slosh_moment, total_mass_kg,
            &dynamic_ltr_result);
    } else {
        s_ltr_degraded = pendulum_active && !trammel.is_valid;
        dynamic_ltr_result.valid = s_imu1_ltr.valid || s_imu2_ltr.valid;
        dynamic_ltr_result.value = ltr;
    }
    if (s_ltr_degraded) {
        ESP_LOGW(TAG, "LTR dynamic model degraded; static fallback active");
        dynamic_ltr_result = s_imu1_ltr.valid ? s_imu1_ltr :
                              s_imu2_ltr.valid ? s_imu2_ltr :
                              (ltr_result_t){.valid=true,.value=ltr};
    }

    float max_safe_ay_warn = 0.0f;
    float max_safe_ay_flip = 0.0f;
    const bool safe_warn_valid = ltr_max_safe_lateral_accel(
        &ltr_config, risk_roll, STATIC_RISK_LTR_THRESHOLD, &max_safe_ay_warn);
    const bool safe_flip_valid = ltr_max_safe_lateral_accel(
        &ltr_config, risk_roll, 1.0f, &max_safe_ay_flip);
    if ((!safe_warn_valid || !safe_flip_valid) && !s_ltr_limit_error_reported) {
        ESP_LOGW(TAG, "Unable to calculate safe lateral acceleration for roll=%.2f deg",
                 risk_roll);
        s_ltr_limit_error_reported = true;
    } else if (safe_warn_valid && safe_flip_valid) {
        s_ltr_limit_error_reported = false;
    }

    const float pitch_cornering_factor = fmaxf(cosf(fabsf(risk_pitch) * DEG_TO_RAD), 0.0f);
    max_safe_ay_warn *= pitch_cornering_factor;
    max_safe_ay_flip *= pitch_cornering_factor;
    const float max_safe_speed_kmh =
        sqrtf(fmaxf(max_safe_ay_warn, 0.2f) * REFERENCE_TURN_RADIUS_M) * 3.6f;
    const bool valid_speed = speed_valid && isfinite(speed_kmh) && speed_kmh >= 0.0f;
    const float speed_m_s = valid_speed ? speed_kmh / 3.6f : 0.0f;
    const float min_turn_radius_m = valid_speed ?
        (speed_m_s * speed_m_s) / fmaxf(max_safe_ay_flip, 0.2f) : 0.0f;
    const bool speed_turn_risk = valid_speed && speed_kmh > 5.0f &&
                                 speed_kmh > max_safe_speed_kmh;

    float predicted_roll_deg = risk_roll;
    if (local_gyro_ok && isfinite(s_front_imu.gyro_rad_s[0])) {
        const float gyro_x_deg_s = s_front_imu.gyro_rad_s[0] *
                                   57.29577951308232f;
        predicted_roll_deg += gyro_x_deg_s * ROLL_PREDICTION_HORIZON_S;
    }
    ltr_result_t predicted_ltr_result = {0};
    const bool predicted_ltr_valid = count > 0 &&
        ltr_calculate(&ltr_config, predicted_roll_deg, risk_lateral_accel,
                      &predicted_ltr_result);
    const float predicted_ltr = predicted_ltr_valid ? predicted_ltr_result.value : 0.0f;
    const bool static_risk = fabsf(ltr) >= STATIC_RISK_LTR_THRESHOLD ||
                             fabsf(risk_roll) >= STATIC_RISK_ROLL_THRESHOLD_DEG;
    const bool dynamic_risk = predicted_ltr_valid &&
        (fabsf(predicted_ltr) >= STATIC_RISK_LTR_THRESHOLD ||
         fabsf(predicted_roll_deg) >= STATIC_RISK_ROLL_THRESHOLD_DEG);

    const float longitudinal_risk_accel = front_ax + long_slosh_ax;
    const ltr_config_t pitch_ltr_config = {
        .cg_height_m = effective_cg_height,
        .track_width_m = s_vehicle_wheelbase_m,
        .gravity_m_s2 = GRAVITY_M_S2,
        .minimum_value = -1.0f,
        .maximum_value = 1.0f,
    };
    const bool pitch_data_valid = local_pitch_ok || remote_pitch_ok;
    ltr_result_t pitch_ltr_result = {0};
    const bool pitch_ltr_valid = pitch_data_valid &&
        ltr_calculate(&pitch_ltr_config, risk_pitch, longitudinal_risk_accel,
                      &pitch_ltr_result);
    const float pitch_ltr = pitch_ltr_valid ? pitch_ltr_result.value : 0.0f;
    float predicted_pitch_deg = risk_pitch;
    if (local_gyro_ok && isfinite(s_front_imu.gyro_rad_s[1])) {
        const float gyro_y_deg_s = s_front_imu.gyro_rad_s[1] * 57.29577951308232f;
        predicted_pitch_deg += gyro_y_deg_s * ROLL_PREDICTION_HORIZON_S;
    }
    ltr_result_t predicted_pitch_ltr_result = {0};
    const bool predicted_pitch_ltr_valid = pitch_data_valid &&
        ltr_calculate(&pitch_ltr_config, predicted_pitch_deg,
                      longitudinal_risk_accel, &predicted_pitch_ltr_result);
    const float predicted_pitch_ltr = predicted_pitch_ltr_valid ?
        predicted_pitch_ltr_result.value : 0.0f;
    const bool pitch_risk = pitch_data_valid &&
        (fabsf(pitch_ltr) >= PITCH_LTR_WARNING_THRESHOLD ||
         fabsf(predicted_pitch_ltr) >= PITCH_LTR_WARNING_THRESHOLD ||
         fabsf(risk_pitch) >= STATIC_PITCH_RISK_THRESHOLD_DEG);

    s_telemetry.roll_deg = risk_roll;
    s_telemetry.pitch_deg = measured_pitch;
    s_telemetry.roll_avg_deg = roll;
    s_telemetry.pitch_avg_deg = fused_pitch;
    s_telemetry.lateral_accel_m_s2 = risk_lateral_accel;
    const bool have_ltr = s_imu1_ltr.valid || s_imu2_ltr.valid;
    s_telemetry.ltr = have_ltr ? ltr : NAN;
    s_telemetry.ltr_static = s_telemetry.ltr;
    s_telemetry.ltr_dynamic = dynamic_ltr_result.valid ?
                              dynamic_ltr_result.value : NAN;
    s_telemetry.bank_angle_deg = bank_angle_deg;
    s_telemetry.suspension_roll_deg = suspension_roll_deg;
    s_telemetry.pitch_ltr = pitch_ltr_valid ? pitch_ltr : NAN;
    s_telemetry.predicted_pitch_ltr = predicted_pitch_ltr_valid ? predicted_pitch_ltr : NAN;
    s_telemetry.max_safe_speed_kmh = safe_warn_valid && have_ltr ? max_safe_speed_kmh : NAN;
    s_telemetry.min_turn_radius_m = safe_flip_valid && valid_speed && have_ltr ? min_turn_radius_m : NAN;
    s_telemetry.predicted_ltr = predicted_ltr_valid ? predicted_ltr : NAN;
    s_telemetry.critical_ltr_threshold = CRITICAL_LTR_THRESHOLD;
    s_telemetry.water_level_cm = level;
    s_telemetry.water_gallons = water_liters(level) / 3.785411784f;
    s_telemetry.water_percent = water_percent;
    s_telemetry.speed_kmh = speed_valid ? speed_kmh : NAN;
    s_telemetry.speed_valid = speed_valid;
    s_telemetry.imu_local_ok = local_ok;
    s_telemetry.imu_local_complete = local_ok && local_accel_ok && local_gyro_ok;
    s_telemetry.imu_remote_ok = remote_ok;
    s_telemetry.water_ok = water_ok;
    s_telemetry.rear_online = rear_online;
    s_telemetry.static_risk = static_risk;
    s_telemetry.speed_turn_risk = speed_turn_risk;
    s_telemetry.dynamic_risk = dynamic_risk;
    s_telemetry.pitch_risk = pitch_risk;
    s_telemetry.front_calibration = calibration_stage(&s_front_calibration, local_ok);
    s_telemetry.rear_calibration = calibration_stage(&s_rear_calibration, remote_ok);
    s_telemetry.tare_epoch=s_tare_epoch;
    s_telemetry.front_window_ms=startup_calibration_elapsed_ms(&s_front_calibration);
    s_telemetry.rear_window_ms=startup_calibration_elapsed_ms(&s_rear_calibration);
    s_telemetry.front_samples=s_front_calibration.samples; s_telemetry.rear_samples=s_rear_calibration.samples;
    s_telemetry.rear_timestamped=s_rear_timestamped; s_telemetry.rear_restart_hold=false;
    s_telemetry.front_calibration_reason=s_front_calibration.reason;
    s_telemetry.rear_calibration_reason=s_rear_calibration.reason;
    s_telemetry.config_valid = s_config_valid;
    s_telemetry.ltr_degraded = s_ltr_degraded;
    s_telemetry.speed_simulated = false;
    s_telemetry.water_simulated = s_assume_full_tank || use_water_override ||
        (s_rear_data.sensor_status_flags & STATUS_WATER_SIMULATED);
    s_telemetry.risk_state = risk_status_evaluate(
        s_front_tare_complete && s_rear_tare_complete, local_ok || remote_ok,
        local_ok && remote_ok && s_rear_timestamped && local_accel_ok && local_gyro_ok &&
        local_pitch_ok && remote_pitch_ok && speed_valid && water_ok && s_config_valid && !s_ltr_degraded &&
        !s_telemetry.speed_simulated && (!s_telemetry.water_simulated || fixed_full_water),
        s_telemetry.ltr, s_telemetry.ltr_dynamic, predicted_ltr, CRITICAL_LTR_THRESHOLD,
        static_risk || dynamic_risk || pitch_risk || speed_turn_risk);
    if (!s_front_tare_complete || !s_rear_tare_complete) {
        s_telemetry.ltr=s_telemetry.ltr_static=s_telemetry.ltr_dynamic=NAN;
        s_telemetry.predicted_ltr=s_telemetry.pitch_ltr=s_telemetry.predicted_pitch_ltr=NAN;
        s_telemetry.max_safe_speed_kmh=s_telemetry.min_turn_radius_m=NAN;
    }
}

static void populate_diagnostic(DiagnosticPayload *d, const MasterTelemetryPayload *t,
                                const gps_module_snapshot_t *gps, int64_t now)
{
    memset(d, 0, sizeof(*d));
    d->magic = DIAGNOSTIC_MAGIC;
    d->version = DIAGNOSTIC_VERSION;
    d->size = sizeof(*d);
    d->boot_id = s_diagnostic_boot_id;
    d->sequence = s_diagnostic_sequence++;
    d->master_us = now;
    d->telemetry = *t;
    d->imu.sample_us = s_front_imu.sample_time_us;
    d->imu.flags = (s_front_imu.online ? DIAG_IMU_ONLINE : 0) |
        (s_front_imu.has_orientation ? DIAG_IMU_ORIENTATION : 0) |
        (s_front_imu.has_linear_acceleration ? DIAG_IMU_ACCELERATION : 0) |
        (s_front_imu.has_gyro ? DIAG_IMU_GYRO : 0);
    d->imu.roll_deg = s_front_imu.has_orientation ? s_front_imu.roll_deg : NAN;
    d->imu.pitch_deg = s_front_imu.has_orientation ? s_front_imu.pitch_deg : NAN;
    d->imu.yaw_deg = s_front_imu.has_orientation ? s_front_imu.yaw_deg : NAN;
    d->imu.ax = s_front_imu.has_linear_acceleration ? s_front_imu.linear_accel_m_s2[0] : NAN;
    d->imu.ay = s_front_imu.has_linear_acceleration ? s_front_imu.linear_accel_m_s2[1] : NAN;
    d->imu.az = s_front_imu.has_linear_acceleration ? s_front_imu.linear_accel_m_s2[2] : NAN;
    d->imu.gx = s_front_imu.has_gyro ? s_front_imu.gyro_rad_s[0] : NAN;
    d->imu.gy = s_front_imu.has_gyro ? s_front_imu.gyro_rad_s[1] : NAN;
    d->imu.gz = s_front_imu.has_gyro ? s_front_imu.gyro_rad_s[2] : NAN;
    const gps_sample_t *g = &gps->sample;
    d->gps.rmc_received_us = g->rmc_received_us;
    d->gps.gga_received_us = g->gga_received_us;
    d->gps.rmc_time_ms = g->rmc_time_of_day_ms;
    d->gps.gga_time_ms = g->gga_time_of_day_ms;
    d->gps.latitude_deg = g->rmc_data_valid ? g->latitude_deg : NAN;
    d->gps.longitude_deg = g->rmc_data_valid ? g->longitude_deg : NAN;
    d->gps.speed_kmh = g->rmc_data_valid ? g->speed_kmh : NAN;
    d->gps.hdop = g->gga_data_valid ? g->hdop : NAN;
    d->gps.rmc_age_ms = gps->validation.rmc_age_ms;
    d->gps.gga_age_ms = gps->validation.gga_age_ms;
    d->gps.epoch_skew_ms = gps->validation.epoch_skew_ms;
    d->gps.satellites = g->satellites;
    d->gps.fix_quality = (uint8_t)g->fix_quality;
    d->gps.validation_state = (uint8_t)gps->validation.state;
    d->gps.flags = (g->has_rmc ? DIAG_GPS_RMC : 0) |
        (g->rmc_status_valid ? DIAG_GPS_RMC_STATUS : 0) |
        (g->rmc_data_valid ? DIAG_GPS_RMC_DATA : 0) |
        (g->rmc_date_valid ? DIAG_GPS_DATE : 0) |
        (g->has_gga ? DIAG_GPS_GGA : 0) | (g->gga_data_valid ? DIAG_GPS_GGA_DATA : 0) |
        (s_telemetry.speed_valid ? DIAG_GPS_SPEED_USABLE : 0);
    d->results.front_roll_deg = s_telemetry.imu_local_ok ? s_front_imu.roll_deg - s_front_roll_offset_deg : NAN;
    d->results.front_pitch_deg = s_telemetry.imu_local_ok ? s_front_imu.pitch_deg - s_front_pitch_offset_deg : NAN;
    d->results.rear_roll_deg = s_telemetry.imu_remote_ok ? s_rear_data.roll_1 - s_rear_roll_offset_deg : NAN;
    d->results.rear_pitch_deg = s_telemetry.imu_remote_ok ? s_rear_data.pitch_1 - s_rear_pitch_offset_deg : NAN;
    d->results.front_ay = s_telemetry.imu_local_ok && s_front_imu.has_linear_acceleration ? s_front_imu.linear_accel_m_s2[1] : NAN;
    d->results.rear_ay = s_telemetry.imu_remote_ok ? s_rear_data.ay_1 : NAN;
    const bool have_imu = s_telemetry.imu_local_ok || s_telemetry.imu_remote_ok;
    d->results.ltr_static = have_imu ? s_telemetry.ltr_static : NAN;
    d->results.ltr_dynamic = have_imu ? s_telemetry.ltr_dynamic : NAN;
    const bool have_bank_inputs = s_telemetry.speed_valid && s_telemetry.speed_kmh >= 10.8f &&
                                 s_telemetry.imu_local_ok &&
                                 s_front_imu.has_gyro && s_front_imu.has_linear_acceleration;
    d->results.bank_deg = have_bank_inputs ? s_telemetry.bank_angle_deg : NAN;
    d->results.suspension_deg = have_bank_inputs ? s_telemetry.suspension_roll_deg : NAN;
    const bool have_pitch = (s_telemetry.imu_local_ok && isfinite(s_front_imu.pitch_deg)) ||
                            (s_telemetry.imu_remote_ok && isfinite(s_rear_data.pitch_1));
    d->results.pitch_ltr = have_pitch ? s_telemetry.pitch_ltr : NAN;
    d->results.predicted_pitch_ltr = have_pitch ? s_telemetry.predicted_pitch_ltr : NAN;
    d->results.max_safe_speed_kmh = have_imu ? s_telemetry.max_safe_speed_kmh : NAN;
    d->results.min_turn_radius_m = have_imu && s_telemetry.speed_valid ? s_telemetry.min_turn_radius_m : NAN;
    d->results.critical_ltr_threshold = s_telemetry.critical_ltr_threshold;
    d->results.water_cm = s_telemetry.water_ok ? s_telemetry.water_level_cm : NAN;
    d->results.water_gallons = s_telemetry.water_ok ? s_telemetry.water_gallons : NAN;
    d->result_flags = (s_telemetry.static_risk ? DIAG_STATIC_RISK : 0) |
        (s_telemetry.dynamic_risk ? DIAG_DYNAMIC_RISK : 0) |
        (s_telemetry.pitch_risk ? DIAG_PITCH_RISK : 0) |
        (s_telemetry.speed_turn_risk ? DIAG_SPEED_RISK : 0) |
        (s_ltr_degraded ? DIAG_LTR_DEGRADED : 0) |
        (s_long_wave_risk ? DIAG_LONG_WAVE_RISK : 0) |
        (s_telemetry.water_simulated ? DIAG_WATER_SIMULATED : 0) |
        (s_config_valid ? DIAG_CONFIG_VALID : 0) |
        (s_telemetry.rear_online ? DIAG_REAR_ONLINE : 0);
    d->front_calibration = s_telemetry.front_calibration;
    d->rear_calibration = s_telemetry.rear_calibration;
    d->stationary_ms = s_gps_imu_fusion.stationary_ms;
}

static void sensor_task(void *arg)
{
    (void)arg;
    while (true) {
        field_espnow_rx_t received = {0};
        if (s_espnow_ready) {
            bool have_rx = field_espnow_receive(&received, pdMS_TO_TICKS(SLAVE_RX_WAIT_MS));
            unsigned received_count = 0U;
            while (have_rx && received_count < 8U) {
                if (received.data_len == sizeof(TankPayload) || received.data_len == sizeof(RearSensorPayload)) {
                    RearSensorPayload checked={0};
                    const bool valid_frame=node_mac_allowed(s_expected_slave_mac,s_slave_mac_fixed,received.source_mac) &&
                        (received.data_len==sizeof(TankPayload) ||
                         rear_sensor_decode(received.raw_data,received.data_len,&checked));
                    if (valid_frame && !s_slave_peer_ready) {
                        (void)register_slave_peer(received.source_mac);
                    }
                    if(valid_frame&&(!s_slave_peer_ready||memcmp(received.source_mac,s_slave_peer_mac,ESP_NOW_ETH_ALEN)==0))
                        master_serial_submit(received.data_len==sizeof(RearSensorPayload)?MASTER_SERIAL_REAR:MASTER_SERIAL_LEGACY,
                            received.received_us,received.raw_data,received.data_len);
                    if (valid_frame && xSemaphoreTake(s_data_mutex, portMAX_DELAY) == pdTRUE) {
                        if (!s_slave_peer_ready || memcmp(received.source_mac,s_slave_peer_mac,ESP_NOW_ETH_ALEN)==0)
                            (void)accept_rear_sample(received.raw_data,received.data_len,received.received_us);
                        xSemaphoreGive(s_data_mutex);
                    } else if(valid_frame) {
                        ESP_LOGE(TAG, "Unable to lock sensor data for rear IMU update");
                    }
                } else {
                    ESP_LOGW(TAG, "ESP-NOW frame ignored: expected %u bytes (legacy %u), got %u",
                             (unsigned)sizeof(RearSensorPayload),(unsigned)sizeof(TankPayload), (unsigned)received.data_len);
                }
                have_rx = field_espnow_receive(&received, 0);
                ++received_count;
            }
        }
        imu_bno085_sample_t sample = {0};
        const bool got_imu_sample = s_imu_ready && imu_module_get_sample(&sample);
        bool new_imu_sample = false;
        if (got_imu_sample) {
            if (sample.sample_time_us != s_last_imu_sample_us) {
                new_imu_sample = true;
                s_last_imu_sample_us = sample.sample_time_us;
            }
        }
        MasterTelemetryPayload outgoing = {0};
        DiagnosticPayload diagnostic = {0};
        CalibrationPayload calibration = {0};
        bool send_calibration = false;
        bool send_telemetry = false;
        bool print_diagnostic = false,print_calibration = false;
        if (xSemaphoreTake(s_data_mutex, portMAX_DELAY) == pdTRUE) {
            gps_module_snapshot_t gps = {0};
            const bool have_gps = gps_module_get_snapshot(&gps);
            float gps_speed_kmh = 0.0f;
            const bool gps_speed_valid =
                get_telemetry_speed(have_gps ? &gps : NULL, &gps_speed_kmh);
            if (sample.sample_time_us > 0) s_front_imu = sample;
            const int64_t freshness_us = esp_timer_get_time();
            if (s_front_imu.sample_time_us <= 0 || freshness_us - s_front_imu.sample_time_us > NODE_MASTER_IMU_AGE_US) {
                s_front_imu.online = false;
                s_front_imu.has_orientation = false;
                s_front_imu.has_linear_acceleration = false;
                s_front_imu.has_gyro = false;
            }
            const bool calibration_speed_valid = have_gps && gps.speed_valid &&
                                                  gps.validation.usable_for_speed;
            calibrate_front_mounting_offset(&s_front_imu, calibration_speed_valid,
                                                               gps.sample.speed_kmh);
            calibrate_rear_mounting_offset(&s_rear_data, s_last_rx_us,
                                                               calibration_speed_valid, gps.sample.speed_kmh);
            const int64_t fusion_now_us = esp_timer_get_time();
            if (new_imu_sample && sample.has_linear_acceleration) {
                gps_imu_fusion_update_acceleration(sample.linear_accel_m_s2[0],
                                                   sample.linear_accel_m_s2[1],
                                                   sample.linear_accel_m_s2[2],
                                                   sample.sample_time_us);
            }
            const int64_t gps_sample_time_us =
                have_gps ? gps.sample.rmc_received_us : 0;
            s_gps_imu_fusion = gps_imu_fusion_evaluate(
                gps_speed_kmh, gps_speed_valid, gps_sample_time_us, fusion_now_us);
            const bool speed_valid = s_gps_imu_fusion.speed_usable;
            const float speed_kmh = speed_valid ?
                s_gps_imu_fusion.corrected_speed_kmh : NAN;
            calculate_telemetry(esp_timer_get_time(), speed_kmh, speed_valid);
            s_telemetry.gps_fix_valid = have_gps && gps.speed_valid &&
                                        gps.validation.usable_for_speed;
            const int64_t now_us = esp_timer_get_time();
            const bool radio_due=s_espnow_ready&&s_slave_peer_ready&&now_us-s_last_telemetry_tx_us>=MASTER_TELEMETRY_INTERVAL_US;
            const bool serial_due=master_serial_ready()&&now_us-s_last_serial_diagnostic_us>=
                (int64_t)CONFIG_CISTABLE_MASTER_SERIAL_PERIOD_MS*1000LL;
            if (radio_due || serial_due) {
                outgoing.magic = MASTER_TELEMETRY_MAGIC;
                outgoing.gps_time_valid =
                    s_telemetry.gps_fix_valid && gps.sample.rmc_date_valid &&
                    gps.sample.rmc_status_valid && gps.sample.rmc_data_valid ? 1U : 0U;
                if (outgoing.gps_time_valid != 0U) {
                    outgoing.utc_year = gps.sample.rmc_year;
                    outgoing.utc_month = gps.sample.rmc_month;
                    outgoing.utc_day = gps.sample.rmc_day;
                    outgoing.utc_hour =
                        (uint8_t)(gps.sample.rmc_time_of_day_ms / 3600000U);
                    outgoing.utc_min =
                        (uint8_t)((gps.sample.rmc_time_of_day_ms / 60000U) % 60U);
                    outgoing.utc_sec =
                        (uint8_t)((gps.sample.rmc_time_of_day_ms / 1000U) % 60U);
                }
                outgoing.speed_kmh = s_telemetry.speed_kmh;
                outgoing.ltr_signed = s_telemetry.ltr_dynamic;
                outgoing.ltr_abs = fabsf(s_telemetry.ltr_dynamic);
                outgoing.ltr_predicted = s_telemetry.predicted_ltr;
                outgoing.ay_effective_ms2 = s_telemetry.lateral_accel_m_s2;
                outgoing.roll_avg_deg = s_telemetry.roll_avg_deg;
                outgoing.pitch_avg_deg = s_telemetry.pitch_avg_deg;
                outgoing.water_level_pct = s_telemetry.water_percent;
                outgoing.current_risk_state = s_telemetry.risk_state;
                outgoing.sensor_quality =
                    (s_telemetry.imu_local_ok ? MASTER_SENSOR_QUALITY_IMU1_OK : 0U) |
                    (s_telemetry.imu_remote_ok ? MASTER_SENSOR_QUALITY_IMU2_OK : 0U) |
                    (s_telemetry.gps_fix_valid ? MASTER_SENSOR_QUALITY_GPS_OK : 0U) |
                    (s_telemetry.water_ok ? MASTER_SENSOR_QUALITY_WATER_OK : 0U);
                populate_diagnostic(&diagnostic, &outgoing, &gps, now_us);
                if(radio_due){send_telemetry=true;s_last_telemetry_tx_us=now_us;}
                if(serial_due){print_diagnostic=true;s_last_serial_diagnostic_us=now_us;}
            }
            const bool radio_cal_due=!send_telemetry&&s_espnow_ready&&s_slave_peer_ready&&now_us-s_last_calibration_tx_us>=1000000;
            const bool serial_cal_due=master_serial_ready()&&now_us-s_last_serial_calibration_us>=1000000;
            if (radio_cal_due || serial_cal_due) {
                calibration.magic=CALIBRATION_MAGIC;calibration.version=1;calibration.size=sizeof(calibration);
                calibration.boot_id=s_diagnostic_boot_id;calibration.epoch=s_tare_epoch;calibration.master_us=now_us;
                calibration.front=calibration_node(&s_front_calibration);calibration.rear=calibration_node(&s_rear_calibration);
                calibration.gps_state=have_gps?(uint8_t)gps.validation.state:0;
                calibration.rear_timestamped=s_rear_timestamped;calibration.rear_restart_hold=0;
                calibration.config_valid=s_config_valid;send_calibration=radio_cal_due;
                if(serial_cal_due){print_calibration=true;s_last_serial_calibration_us=now_us;}
            }
            xSemaphoreGive(s_data_mutex);
            xSemaphoreGive(s_ap_send_sem);
        }
        if (send_telemetry || send_calibration) {
            const int64_t tx_now_us = esp_timer_get_time();
            if (tx_now_us >= s_master_tx_retry_after_us &&
                xSemaphoreTake(s_master_espnow_tx_ready_sem, 0) == pdTRUE) {
                const esp_err_t err = esp_now_send(
                    s_slave_peer_mac, send_calibration?(const uint8_t *)&calibration:(const uint8_t *)&diagnostic,
                    send_calibration?sizeof(calibration):sizeof(diagnostic));
                if(err==ESP_OK && send_calibration)s_last_calibration_tx_us=tx_now_us;
                if (err != ESP_OK) {
                    xSemaphoreGive(s_master_espnow_tx_ready_sem);
                    s_master_tx_retry_after_us =
                        tx_now_us + MASTER_ESPNOW_RETRY_DELAY_US;
                    static int64_t last_enqueue_error_log_us;
                    if (tx_now_us - last_enqueue_error_log_us >=
                        MASTER_ESPNOW_ERROR_LOG_INTERVAL_US) {
                        ESP_LOGW(TAG, "No se pudo encolar telemetria al Slave: %s; reintentando",
                                 esp_err_to_name(err));
                        last_enqueue_error_log_us = tx_now_us;
                    }
                }
            }
        }
        /* La tarea de sensores solo copia a la cola: la escritura queda fuera de sus mutex. */
        if(print_diagnostic)master_serial_submit(MASTER_SERIAL_DIAGNOSTIC,diagnostic.master_us,&diagnostic,sizeof(diagnostic));
        if(print_calibration)master_serial_submit(MASTER_SERIAL_CALIBRATION,calibration.master_us,&calibration,sizeof(calibration));
        vTaskDelay(NODE_DELAY_TICKS(SENSOR_TASK_PERIOD_MS));
    }
}

static void gui_task(void *arg)
{
    (void)arg;
    while (true) {
        gps_module_snapshot_t gps = {0};
        display_telemetry_t telemetry = {0};
        gps_imu_fusion_result_t fusion = {0};
        const bool have_gps = gps_module_get_snapshot(&gps);
        if (xSemaphoreTake(s_data_mutex, portMAX_DELAY) == pdTRUE) {
            telemetry = s_telemetry;
            fusion = s_gps_imu_fusion;
            xSemaphoreGive(s_data_mutex);
        }
        telemetry.speed_kmh = fusion.speed_usable ?
            fusion.corrected_speed_kmh : NAN;
        telemetry.speed_valid = fusion.speed_usable;
        if (s_display_ready) display_module_update(have_gps ? &gps : NULL, &telemetry);
        vTaskDelay(NODE_DELAY_TICKS(CONFIG_CISTABLE_MASTER_GUI_MS));
    }
}

void app_main(void)
{
    uint8_t startup_mac[6];
    if (esp_read_mac(startup_mac, ESP_MAC_WIFI_STA) == ESP_OK)
        ESP_LOGI(TAG, "Master S3 MAC=" MACSTR, MAC2STR(startup_mac));
    s_slave_mac_fixed = NODE_SLAVE_MAC_TEXT[0] != '\0';
    if (s_slave_mac_fixed && !node_parse_mac(NODE_SLAVE_MAC_TEXT, s_expected_slave_mac)) {
        ESP_LOGE(TAG, "MAC del Slave invalida: menuconfig > Cistable > Radio y red auxiliar");
        return;
    }
    if (!initialize_local_tank_profile()) {
        ESP_LOGE(TAG, "Perfil local invalido: revisar menuconfig > Cisterna LTR");
        return;
    }
    if (!node_pinout_valid()) {
        ESP_LOGE(TAG, "PINOUT PENDIENTE/INVALIDO: revisar menuconfig > Cistable > Pines y cableado; no se activan perifericos");
        return;
    }
    s_diagnostic_boot_id = esp_random();
    gps_imu_fusion_reset();
    s_data_mutex = xSemaphoreCreateMutex();
    if (s_data_mutex == NULL) { ESP_LOGE(TAG, "No se pudo crear el mutex"); return; }
    s_ap_send_sem = xSemaphoreCreateBinary();
    if (s_ap_send_sem == NULL) { ESP_LOGE(TAG, "No se pudo crear el semaforo de envio"); return; }
    s_master_espnow_tx_ready_sem = xSemaphoreCreateBinary();
    if (s_master_espnow_tx_ready_sem == NULL) {
        ESP_LOGE(TAG, "No se pudo crear el semaforo de transmision ESP-NOW");
        return;
    }
    xSemaphoreGive(s_master_espnow_tx_ready_sem);
    const int serial_result=master_serial_start();
    if(serial_result!=ESP_OK)ESP_LOGE(TAG,"No se pudo iniciar el monitor completo: %s",esp_err_to_name(serial_result));
    ESP_ERROR_CHECK(board_shared_spi_init());
    gps_module_start();
    xTaskCreate(imu_init_task, "imu_init", 4096, NULL, 3, NULL);
    xTaskCreate(display_init_task, "display_init", 8192, NULL, 2, NULL);
    xTaskCreate(espnow_init_task, "espnow_init", 4096, NULL, 3, NULL);
    xTaskCreate(sensor_task, "rollover_sensor", 8192, NULL, 5, NULL);
    xTaskCreate(gui_task, "rollover_gui", 4096, NULL, 2, NULL);
    xTaskCreate(network_init_task, "network_init", 4096, NULL, 2, NULL);
#if CONFIG_CISTERNA_CAL_CONSOLE_ENABLED
    xTaskCreate(calibration_console_task, "cal_console", 4096, NULL, 1, NULL);
#endif
}
