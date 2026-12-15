#include "sd_recorder.h"

#include <cstring>
#include "sdkconfig.h"
#include "node_runtime_config.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace {
constexpr unsigned kQueueLength = CONFIG_CISTABLE_SD_QUEUE_LENGTH;
constexpr int64_t kFlushIntervalUs = (int64_t)CONFIG_CISTABLE_SD_FLUSH_MS * 1000LL;
constexpr int64_t kRetryIntervalUs = (int64_t)CONFIG_CISTABLE_SD_RETRY_MS * 1000LL;
const char *TAG = "SD_RECORDER";
QueueHandle_t queue;
bool ready;
recording::SystemSample counters = {};
esp_err_t (*mount_card)();
void (*unmount_card)();

void increment(uint32_t &value) { __atomic_add_fetch(&value, 1U, __ATOMIC_RELAXED); }
uint32_t get(const uint32_t &value) { return __atomic_load_n(&value, __ATOMIC_RELAXED); }

void submit(const recording::Record &record)
{
    if (!CONFIG_CISTABLE_SD_ACTIVE) return;
    if (!queue || xQueueSend(queue, &record, 0) != pdTRUE) {
        if (record.kind == recording::Kind::Rear) increment(counters.dropped_rear);
        else if (record.kind == recording::Kind::Water) increment(counters.dropped_water);
        else increment(counters.dropped_master);
        return;
    }
    const uint32_t used = uxQueueMessagesWaiting(queue);
    uint32_t peak = get(counters.queue_peak);
    while (used > peak && !__atomic_compare_exchange_n(&counters.queue_peak, &peak,
           used, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

recording::SystemSample snapshot()
{
    recording::SystemSample result = {};
    result.free_heap = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    result.minimum_heap = heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT);
    result.queue_used = uxQueueMessagesWaiting(queue);
#define READ_COUNTER(field) result.field = get(counters.field)
    READ_COUNTER(queue_peak); READ_COUNTER(dropped_master); READ_COUNTER(dropped_rear);
    READ_COUNTER(dropped_water); READ_COUNTER(lost_io_records); READ_COUNTER(mount_errors);
    READ_COUNTER(write_errors); READ_COUNTER(invalid_packets); READ_COUNTER(foreign_packets);
    READ_COUNTER(tx_success); READ_COUNTER(tx_failure); READ_COUNTER(tx_skipped);
#undef READ_COUNTER
    return result;
}

void logger_task(void *)
{
    recording::Session session;
    const uint32_t boot_id = esp_random();
    int64_t next_retry_us = 0, last_flush_us = 0;
    bool mounted = false;
    while (true) {
        int64_t now = esp_timer_get_time();
        if (!mounted) {
            if (now < next_retry_us) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
            const esp_err_t result = mount_card();
            if (result != ESP_OK) {
                increment(counters.mount_errors);
                ESP_LOGW(TAG, "SD no disponible: %s; se conservan colas limitadas y contadores",
                         esp_err_to_name(result));
                next_retry_us = esp_timer_get_time() + kRetryIntervalUs;
                continue;
            }
            mounted = true;
            if (!session.open("/sdcard", boot_id, esp_reset_reason(), CONFIG_IDF_TARGET,
                              __DATE__ " " __TIME__)) {
                increment(counters.write_errors);
                ESP_LOGE(TAG, "No se pudo crear/sincronizar la sesion SD; nuevo intento en %d ms", CONFIG_CISTABLE_SD_RETRY_MS);
                unmount_card();
                mounted = false;
                next_retry_us = esp_timer_get_time() + kRetryIntervalUs;
                continue;
            }
            __atomic_store_n(&ready, true, __ATOMIC_RELEASE);
            ESP_LOGI(TAG, "Sesion %s: registro relativo activo, no requiere GPS", session.path());
            last_flush_us = 0;
        }
        recording::Record record = {};
        bool ok = true;
        if (xQueueReceive(queue, &record, pdMS_TO_TICKS(100)) == pdTRUE) {
            ok = session.append(record);
            if (!ok) increment(counters.lost_io_records);
        }
        now = esp_timer_get_time();
        if (ok && (last_flush_us == 0 || now - last_flush_us >= kFlushIntervalUs)) {
            ok = session.system(now, snapshot()) && session.flush();
            last_flush_us = now;
        }
        if (!ok) {
            increment(counters.write_errors);
            __atomic_store_n(&ready, false, __ATOMIC_RELEASE);
            ESP_LOGE(TAG, "Error de escritura/sincronizacion; se cierra la sesion y se reintentara sin bloquear sensores");
            session.close();
            unmount_card();
            mounted = false;
            next_retry_us = esp_timer_get_time() + kRetryIntervalUs;
        }
    }
}
}

esp_err_t sd_recorder_start(esp_err_t (*mount_function)(), void (*unmount_function)())
{
    if (!CONFIG_CISTABLE_SD_ACTIVE) return ESP_OK;
    if (queue || !mount_function || !unmount_function) return ESP_ERR_INVALID_STATE;
    mount_card = mount_function;
    unmount_card = unmount_function;
    queue = xQueueCreate(kQueueLength, sizeof(recording::Record));
    if (!queue) return ESP_ERR_NO_MEM;
    if (xTaskCreate(logger_task, "sd_recorder", 8192, nullptr, 1, nullptr) != pdPASS) {
        vQueueDelete(queue);
        queue = nullptr;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool sd_recorder_ready() { return __atomic_load_n(&ready, __ATOMIC_ACQUIRE); }

void sd_recorder_receive(const uint8_t *source, const uint8_t *expected,
                         const uint8_t *data, int length)
{
    if (!source || !expected || memcmp(source, expected, 6) != 0) {
        increment(counters.foreign_packets);
        return;
    }
    recording::Record record = {};
    record.received_us = esp_timer_get_time();
    if (length > 0 && diagnostic_decode(data, static_cast<size_t>(length), &record.data.diagnostic)) {
        record.kind = recording::Kind::Diagnostic;
    } else if(length>0 && calibration_decode(data,static_cast<size_t>(length),&record.data.calibration)) {
        record.kind=recording::Kind::Calibration;
    } else if (data && length == sizeof(MasterTelemetryPayload)) {
        memcpy(&record.data.legacy, data, sizeof(record.data.legacy));
        if (record.data.legacy.magic != MASTER_TELEMETRY_MAGIC) {
            increment(counters.invalid_packets);
            return;
        }
        record.kind = recording::Kind::Legacy;
    } else {
        increment(counters.invalid_packets);
        return;
    }
    submit(record);
}

void sd_recorder_rear(int64_t now, const recording::RearSample &sample)
{
    recording::Record record = {};
    record.received_us = now;
    record.kind = recording::Kind::Rear;
    record.data.rear = sample;
    submit(record);
}

void sd_recorder_water(int64_t now, const recording::WaterSample &sample)
{
    recording::Record record = {};
    record.received_us = now;
    record.kind = recording::Kind::Water;
    record.data.water = sample;
    submit(record);
}

void sd_recorder_tx_result(bool success)
{
    if (success) increment(counters.tx_success);
    else increment(counters.tx_failure);
}
void sd_recorder_tx_skipped() { increment(counters.tx_skipped); }
