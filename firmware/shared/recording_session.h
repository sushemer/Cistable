#pragma once

#include <stdint.h>
#include <stdio.h>
#include "diagnostic_payload.h"
#include "calibration_payload.h"

namespace recording {

struct RearSample {
    int64_t orientation_us, acceleration_us;
    float roll_deg, pitch_deg, yaw_deg, ax, ay, az;
    uint8_t initialized, orientation_valid, acceleration_valid, updated_reports;
};
struct WaterSample {
    int64_t last_valid_us;
    float reading, last_valid_reading;
    uint8_t valid, simulated, relay_on, error;
    uint8_t fixed_full;
};
struct SystemSample {
    uint32_t free_heap, minimum_heap, queue_used, queue_peak;
    uint32_t dropped_master, dropped_rear, dropped_water, lost_io_records;
    uint32_t mount_errors, write_errors, invalid_packets, foreign_packets;
    uint32_t tx_success, tx_failure, tx_skipped;
};
enum class Kind : uint8_t { Diagnostic, Legacy, Rear, Water, Calibration };
struct Record {
    int64_t received_us;
    Kind kind;
    union {
        DiagnosticPayload diagnostic;
        MasterTelemetryPayload legacy;
        RearSample rear;
        WaterSample water;
        CalibrationPayload calibration;
    } data;
};

/* Single writer. Filesystem access belongs exclusively to the logger task. */
class Session {
public:
    using Writer = size_t (*)(const void *, size_t, size_t, FILE *);
    explicit Session(Writer writer = fwrite) : writer_(writer) {}
    ~Session() { close(); }
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    bool open(const char *root, uint32_t boot_id, uint32_t reset_reason,
              const char *target, const char *build);
    bool append(const Record &record);
    bool system(int64_t now_us, const SystemSample &sample);
    bool flush();
    void close();
    const char *path() const { return path_; }
private:
    enum Component { Front, Rear, Gps, Water, Results, Radio, System, Events, Calibration, Metadata, Count };
    bool line(Component component, const char *text);
    bool master(const Record &record, const DiagnosticPayload *diagnostic,
                const MasterTelemetryPayload &telemetry);
    bool name_from_gps(const MasterTelemetryPayload &telemetry);
    Writer writer_;
    FILE *file_ = nullptr;
    bool dirty_ = false;
    char path_[160] = {};
    char file_path_[192] = {};
    bool gps_named_ = false;
    bool have_master_ = false;
    uint32_t master_boot_ = 0, master_sequence_ = 0;
    uint8_t last_gps_state_ = 255, last_front_cal_ = 255, last_rear_cal_ = 255;
};
}
