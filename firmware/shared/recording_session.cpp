#include "recording_session.h"

#include <stdarg.h>
#include <errno.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#endif

namespace recording {
namespace {
struct Row {
    char text[1536] = {};
    size_t used = 0;
    bool ok = true;
    void add(const char *format, ...) {
        if (!ok) return;
        va_list args;
        va_start(args, format);
        const int n = vsnprintf(text + used, sizeof(text) - used, format, args);
        va_end(args);
        if (n < 0 || static_cast<size_t>(n) >= sizeof(text) - used) { ok = false; return; }
        used += static_cast<size_t>(n);
    }
};

bool leap(unsigned year) { return year % 4U == 0U && (year % 100U || year % 400U == 0U); }

bool configure_timezone()
{
#ifdef _WIN32
    if (_putenv("TZ=PST8PDT") != 0) return false;
    _tzset();
#else
    if (setenv("TZ", "PST8PDT,M3.2.0,M11.1.0", 1) != 0) return false;
    tzset();
#endif
    return true;
}

int64_t days_from_civil(int year, unsigned month, unsigned day)
{
    year -= month <= 2;
    const int era = year / 400;
    const unsigned y = static_cast<unsigned>(year - era * 400);
    const unsigned m = static_cast<unsigned>(static_cast<int>(month) + (month > 2 ? -3 : 9));
    const unsigned doy = (153 * m + 2) / 5 + day - 1;
    return static_cast<int64_t>(era) * 146097 + y * 365 + y / 4 - y / 100 + doy - 719468;
}

void tijuana_string(const MasterTelemetryPayload &t, char *output, size_t size)
{
    output[0] = '\0';
    const int64_t seconds = days_from_civil(t.utc_year, t.utc_month, t.utc_day) * 86400 +
        t.utc_hour * 3600 + t.utc_min * 60 + t.utc_sec;
    const time_t epoch = static_cast<time_t>(seconds);
    if (static_cast<int64_t>(epoch) != seconds) return;
    struct tm *local = localtime(&epoch); // Only the recorder task calls this code.
    if (local) strftime(output, size, "%Y-%m-%dT%H:%M:%S%z", local);
}

bool synchronize(FILE *file)
{
    if (fflush(file) != 0) return false;
#ifdef _WIN32
    return _commit(_fileno(file)) == 0;
#else
    return fsync(fileno(file)) == 0;
#endif
}

bool utc_strings(const MasterTelemetryPayload &t, char *utc, size_t capacity)
{
    static const unsigned days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    utc[0] = '\0';
    if (t.gps_time_valid != 1 || t.utc_year < 1970 || t.utc_year > 9999 ||
        t.utc_month < 1 || t.utc_month > 12 || t.utc_day < 1 ||
        t.utc_day > days[t.utc_month - 1] + (t.utc_month == 2 && leap(t.utc_year)) ||
        t.utc_hour > 23 || t.utc_min > 59 || t.utc_sec > 59) return false;
    return snprintf(utc, capacity, "%04u-%02u-%02uT%02u:%02u:%02uZ",
        t.utc_year, t.utc_month, t.utc_day, t.utc_hour, t.utc_min, t.utc_sec) > 0;
}

void prefix(Row &row, const Record &record, const DiagnosticPayload *d,
            const MasterTelemetryPayload &t)
{
    char utc[32], tijuana[40] = {};
    const bool valid_utc = utc_strings(t, utc, sizeof(utc));
    if (valid_utc) tijuana_string(t, tijuana, sizeof(tijuana));
    row.add("%lld,", static_cast<long long>(record.received_us));
    if (d) row.add("%lu,%lld,%lu,", static_cast<unsigned long>(d->boot_id),
                  static_cast<long long>(d->master_us), static_cast<unsigned long>(d->sequence));
    else row.add(",,,");
    row.add("%s,%s,%u,", utc, tijuana, valid_utc ? 1U : 0U);
}

const char kCsvHeader[] =
    "tipo,tiempo_us,schema,rear_boot,reset_reason,target,build,rear_rx_us,master_boot,master_us,"
    "sequence,rmc_utc,rmc_tijuana,utc_valid,front_sample_us,imu_flags,calibration,roll_deg,pitch_deg,yaw_deg,"
    "ax_ms2,ay_ms2,az_ms2,gx_rad_s,gy_rad_s,gz_rad_s,rear_read_us,orientation_read_us,acceleration_read_us,initialized,"
    "orientation_valid,acceleration_valid,updated_reports,validation_state,gps_flags,satellites,fix_quality,hdop,latitude_deg,longitude_deg,"
    "raw_speed_kmh,used_speed_kmh,rmc_received_us,gga_received_us,rmc_epoch_ms,gga_epoch_ms,rmc_age_ms,gga_age_ms,epoch_skew_ms,imu_stationary_ms,"
    "last_valid_us,valid,simulated,relay_on,error,reading,last_valid_reading,fixed_full,assumed_pct,legacy,"
    "risk,quality,result_flags,front_calibration,rear_calibration,speed_kmh,ltr_signed,ltr_abs,ltr_predicted,ay_effective_ms2,"
    "roll_avg_deg,pitch_avg_deg,water_pct,front_roll_deg,front_pitch_deg,rear_roll_deg,rear_pitch_deg,front_ay_ms2,rear_ay_ms2,ltr_static,"
    "ltr_dynamic,bank_deg,suspension_deg,pitch_ltr,predicted_pitch_ltr,max_safe_speed_kmh,min_turn_radius_m,critical_ltr_threshold,water_cm,water_gallons,"
    "sequence_gap,duplicate_or_out_of_order,master_restarted,rear_us,free_heap,minimum_heap,queue_used,queue_peak,dropped_master,dropped_rear,"
    "dropped_water,lost_io_records,mount_errors,write_errors,invalid_packets,foreign_packets,tx_success,tx_failure,tx_skipped,event,"
    "gps_state,tare_epoch,rear_timestamped,rear_restart_hold,config_valid,front_stage,front_reason,front_last_reset_reason,front_samples,front_window_ms,"
    "front_resets,front_roll_zero_deg,front_pitch_zero_deg,rear_stage,rear_reason,rear_last_reset_reason,rear_samples,rear_window_ms,rear_resets,rear_roll_zero_deg,"
    "rear_pitch_zero_deg\n";
constexpr unsigned kColumnCount = 131;
const char *const types[] = {"IMU_FRONTAL", "IMU_TRASERA", "GPS", "AGUA", "RESULTADOS", "RADIO", "SISTEMA", "EVENTO", "CALIBRACION", "SESION"};
const uint8_t columns_0[] = {7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25};
const uint8_t columns_1[] = {26,27,28,29,30,31,32,17,18,19,20,21,22};
const uint8_t columns_2[] = {7,8,9,10,11,12,13,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49};
const uint8_t columns_3[] = {26,50,51,52,53,54,55,56,57,58};
const uint8_t columns_4[] = {7,8,9,10,11,12,13,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89};
const uint8_t columns_5[] = {7,8,9,10,11,12,13,59,90,91,92};
const uint8_t columns_6[] = {93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108};
const uint8_t columns_7[] = {7,8,9,10,109,110,63,64};
const uint8_t columns_8[] = {7,8,9,111,110,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,130};
const uint8_t columns_9[] = {2,3,4,5,6};
const uint8_t *const columns[] = {columns_0,columns_1,columns_2,columns_3,columns_4,columns_5,columns_6,columns_7,columns_8,columns_9};
const uint8_t counts[] = {19,13,24,10,38,11,16,8,24,5};

int make_directory(const char *path)
{
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0777);
#endif
}
}

bool Session::open(const char *root, uint32_t boot_id, uint32_t reset_reason,
                   const char *target, const char *build)
{
    close();
    if (!configure_timezone()) return false;
    bool created = false;
    for (unsigned session = 1; session <= 999999U; ++session) {
        const int n = snprintf(path_, sizeof(path_), "%s/S%06u", root, session);
        if (n < 0 || static_cast<size_t>(n) >= sizeof(path_)) return false;
        if (make_directory(path_) == 0) { created = true; break; }
        if (errno != EEXIST) return false;
    }
    if (!created) return false;
    gps_named_ = false;
    snprintf(file_path_, sizeof(file_path_), "%s/REGISTRO.CSV", path_);
    file_ = fopen(file_path_, "w");
    if (!file_) return false;
    const size_t header_size = sizeof(kCsvHeader)-1;
    if (writer_(kCsvHeader, 1, header_size, file_) != header_size) { close(); return false; }
    dirty_ = true;
    Row row;
    row.add("2,%lu,%lu,", static_cast<unsigned long>(boot_id), static_cast<unsigned long>(reset_reason));
    const char *labels[] = {target, build};
    for (unsigned i=0; i<2; ++i) {
        if (!labels[i] || strchr(labels[i], '\n') || strchr(labels[i], '\r')) { close(); return false; }
        row.add("\"");
        for (const char *c=labels[i]; *c; ++c) {
            if (*c=='"') row.add("\"\"");
            else row.add("%c", *c);
        }
        row.add(i==0 ? "\"," : "\"\n");
    }
    if (!row.ok || !line(Metadata, row.text) || !flush()) { close(); return false; }
    have_master_ = false;
    last_gps_state_ = last_front_cal_ = last_rear_cal_ = 255;
    return true;
}

bool Session::line(Component component, const char *text)
{
    if (!file_ || !text || component >= Count) return false;
    struct Field { const char *text; size_t size; } values[38] = {};
    const char *cursor=text;
    unsigned count=0;
    for (;;) {
        if (count >= counts[component]) return false;
        const char *start=cursor;
        bool quoted=false;
        while (*cursor && (*cursor!='\n' || quoted)) {
            if (*cursor=='"') {
                if (quoted && cursor[1]=='"') { cursor+=2; continue; }
                quoted=!quoted;
            }
            if (*cursor==',' && !quoted) break;
            ++cursor;
        }
        if (quoted) return false;
        values[count++]={start, static_cast<size_t>(cursor-start)};
        if (*cursor==',') { ++cursor; continue; }
        if (*cursor!='\n' || cursor[1]!='\0') return false;
        break;
    }
    if (count != counts[component]) return false;
    auto write=[&](const char *data, size_t bytes) { return writer_(data,1,bytes,file_)==bytes; };
    auto commas=[&](unsigned n) {
        static const char blanks[] = ",,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,";
        while (n) {
            const unsigned block=n<sizeof(blanks)-1 ? n : sizeof(blanks)-1;
            if (!write(blanks,block)) return false;
            n-=block;
        }
        return true;
    };
    if (!write(types[component],strlen(types[component]))) return false;
    unsigned pending=1;
    for (unsigned column=1; column<kColumnCount; ++column) {
        Field value={nullptr,0};
        if (column==1 && component!=Metadata) value=values[0];
        else for (unsigned i=0; i<count; ++i)
            if (columns[component][i]==column) { value=values[i]; break; }
        if (value.size) {
            if (!commas(pending) || !write(value.text,value.size)) return false;
            pending=1;
        } else ++pending;
    }
    if (!commas(pending-1) || !write("\n",1)) return false;
    dirty_=true;
    return true;
}

bool Session::name_from_gps(const MasterTelemetryPayload &t)
{
    if (!file_) return false;
    char utc[32], local[40] = {};
    if (gps_named_ || !utc_strings(t, utc, sizeof(utc))) return true;
    tijuana_string(t, local, sizeof(local));
    if (strlen(local) < 19) return true;
    char candidate[192];
    const int length = snprintf(candidate, sizeof(candidate),
        "%s/LTR_CAL_%.4s%.2s%.2s_%.2s%.2s%.2s.csv", path_,
        local, local+5, local+8, local+11, local+14, local+17);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(candidate)) return false;
    struct stat existing;
    if (stat(candidate, &existing) == 0 || errno != ENOENT) return false;
    if (!flush()) return false;
    const int closed = fclose(file_);
    file_ = nullptr;
    if (closed != 0) return false;
    if (rename(file_path_, candidate) != 0) {
        file_ = fopen(file_path_, "a");
        return false;
    }
    memcpy(file_path_, candidate, static_cast<size_t>(length)+1);
    file_ = fopen(file_path_, "a");
    if (!file_) return false;
    gps_named_ = true;
    return true;
}

bool Session::master(const Record &record, const DiagnosticPayload *d,
                      const MasterTelemetryPayload &t)
{
    if (!name_from_gps(t)) return false;
    Row row;
    if (d) {
        prefix(row, record, d, t);
        row.add("%lld,%u,%u,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g\n",
            static_cast<long long>(d->imu.sample_us), d->imu.flags, d->front_calibration,
            d->imu.roll_deg, d->imu.pitch_deg, d->imu.yaw_deg,
            d->imu.ax, d->imu.ay, d->imu.az, d->imu.gx, d->imu.gy, d->imu.gz);
        if (!row.ok || !line(Front, row.text)) return false;
        row = Row{};
        prefix(row, record, d, t);
        row.add("%u,%u,%u,%u,%.7g,%.9g,%.9g,%.7g,%.7g,%lld,%lld,%lu,%lu,%lu,%lu,%lu,%lu\n",
            d->gps.validation_state, d->gps.flags, d->gps.satellites, d->gps.fix_quality,
            d->gps.hdop, d->gps.latitude_deg, d->gps.longitude_deg, d->gps.speed_kmh,
            (d->gps.flags & DIAG_GPS_SPEED_USABLE) ? t.speed_kmh : NAN,
            static_cast<long long>(d->gps.rmc_received_us), static_cast<long long>(d->gps.gga_received_us),
            static_cast<unsigned long>(d->gps.rmc_time_ms), static_cast<unsigned long>(d->gps.gga_time_ms),
            static_cast<unsigned long>(d->gps.rmc_age_ms), static_cast<unsigned long>(d->gps.gga_age_ms),
            static_cast<unsigned long>(d->gps.epoch_skew_ms), static_cast<unsigned long>(d->stationary_ms));
        if (!row.ok || !line(Gps, row.text)) return false;
    }
    row = Row{};
    prefix(row, record, d, t);
    row.add("%u,%u,%u,", d ? 0U : 1U, t.current_risk_state, t.sensor_quality);
    if (d) row.add("%u,%u,%u,", d->result_flags, d->front_calibration, d->rear_calibration);
    else row.add(",,,");
    const bool have_imu = t.sensor_quality &
        (MASTER_SENSOR_QUALITY_IMU1_OK | MASTER_SENSOR_QUALITY_IMU2_OK);
    const bool have_speed = d ? (d->gps.flags & DIAG_GPS_SPEED_USABLE) :
        (t.sensor_quality & MASTER_SENSOR_QUALITY_GPS_OK);
    row.add("%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g",
        have_speed ? t.speed_kmh : NAN,
        have_imu ? t.ltr_signed : NAN, have_imu ? t.ltr_abs : NAN,
        have_imu ? t.ltr_predicted : NAN, have_imu ? t.ay_effective_ms2 : NAN,
        have_imu ? t.roll_avg_deg : NAN, have_imu ? t.pitch_avg_deg : NAN,
        (t.sensor_quality & MASTER_SENSOR_QUALITY_WATER_OK) ? t.water_level_pct : NAN);
    if (d) {
        const auto &r = d->results;
        row.add(",%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g",
            r.front_roll_deg, r.front_pitch_deg, r.rear_roll_deg, r.rear_pitch_deg,
            r.front_ay, r.rear_ay, r.ltr_static, r.ltr_dynamic, r.bank_deg, r.suspension_deg,
            r.pitch_ltr, r.predicted_pitch_ltr, r.max_safe_speed_kmh, r.min_turn_radius_m,
            r.critical_ltr_threshold, r.water_cm, r.water_gallons);
    } else for (unsigned i = 0; i < 17; ++i) row.add(",");
    row.add("\n");
    if (!row.ok || !line(Results, row.text)) return false;

    row = Row{};
    prefix(row, record, d, t);
    uint32_t gap = 0;
    bool out_of_order = false, restarted = false;
    if (d) {
        restarted = have_master_ && master_boot_ != d->boot_id;
        if (have_master_ && !restarted) {
            const uint32_t delta = d->sequence - master_sequence_;
            out_of_order = delta == 0 || delta >= UINT32_C(0x80000000);
            if (!out_of_order) gap = delta - 1;
        }
        if (!out_of_order) { master_boot_ = d->boot_id; master_sequence_ = d->sequence; have_master_ = true; }
    }
    row.add("%u,%lu,%u,%u\n", d ? 0U : 1U, static_cast<unsigned long>(gap), out_of_order, restarted);
    if (!row.ok || !line(Radio, row.text)) return false;
    if (d && (restarted || last_gps_state_ != d->gps.validation_state ||
        last_front_cal_ != d->front_calibration || last_rear_cal_ != d->rear_calibration)) {
        row = Row{};
        row.add("%lld,%lu,%lld,%lu,%s,%u,%u,%u\n", static_cast<long long>(record.received_us),
            static_cast<unsigned long>(d->boot_id), static_cast<long long>(d->master_us),
            static_cast<unsigned long>(d->sequence), restarted ? "MASTER_RESTART" : "STATE",
            d->gps.validation_state, d->front_calibration, d->rear_calibration);
        if (!row.ok || !line(Events, row.text)) return false;
        last_gps_state_ = d->gps.validation_state;
        last_front_cal_ = d->front_calibration;
        last_rear_cal_ = d->rear_calibration;
    }
    return true;
}

bool Session::append(const Record &record)
{
    Row row;
    switch (record.kind) {
    case Kind::Calibration: {
        const auto &p=record.data.calibration;
        row.add("%lld,%lu,%lld,%lu,%u,%u,%u,%u",static_cast<long long>(record.received_us),
            static_cast<unsigned long>(p.boot_id),static_cast<long long>(p.master_us),static_cast<unsigned long>(p.epoch),
            p.gps_state,p.rear_timestamped,p.rear_restart_hold,p.config_valid);
        const CalibrationNode nodes[]={p.front,p.rear};
        for(const auto &n:nodes)row.add(",%u,%u,%u,%lu,%lu,%lu,%.7g,%.7g",n.state,n.reason,n.last_reset_reason,
            static_cast<unsigned long>(n.samples),static_cast<unsigned long>(n.window_ms),static_cast<unsigned long>(n.resets),
            n.state==2?n.roll_zero_deg:NAN,n.state==2?n.pitch_zero_deg:NAN);
        row.add("\n");return row.ok&&line(Calibration,row.text);
    }
    case Kind::Diagnostic:
        return master(record, &record.data.diagnostic, record.data.diagnostic.telemetry);
    case Kind::Legacy:
        return master(record, nullptr, record.data.legacy);
    case Kind::Rear: {
        const auto &r = record.data.rear;
        row.add("%lld,%lld,%lld,%u,%u,%u,%u,%.7g,%.7g,%.7g,%.7g,%.7g,%.7g\n",
            static_cast<long long>(record.received_us), static_cast<long long>(r.orientation_us),
            static_cast<long long>(r.acceleration_us), r.initialized, r.orientation_valid,
            r.acceleration_valid, r.updated_reports, r.roll_deg, r.pitch_deg, r.yaw_deg, r.ax, r.ay, r.az);
        return row.ok && line(Rear, row.text);
    }
    case Kind::Water: {
        const auto &w = record.data.water;
        row.add("%lld,%lld,%u,%u,%u,%u,%.7g,%.7g,%u,%.7g\n", static_cast<long long>(record.received_us),
            static_cast<long long>(w.last_valid_us), w.valid, w.simulated, w.relay_on,
            w.error, w.reading, w.last_valid_reading, w.fixed_full, w.fixed_full ? 100.0f : NAN);
        return row.ok && line(Water, row.text);
    }
    }
    return false;
}

bool Session::system(int64_t now, const SystemSample &s)
{
    Row row;
    row.add("%lld,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu\n",
        static_cast<long long>(now), static_cast<unsigned long>(s.free_heap),
        static_cast<unsigned long>(s.minimum_heap), static_cast<unsigned long>(s.queue_used),
        static_cast<unsigned long>(s.queue_peak), static_cast<unsigned long>(s.dropped_master),
        static_cast<unsigned long>(s.dropped_rear), static_cast<unsigned long>(s.dropped_water),
        static_cast<unsigned long>(s.lost_io_records), static_cast<unsigned long>(s.mount_errors),
        static_cast<unsigned long>(s.write_errors), static_cast<unsigned long>(s.invalid_packets),
        static_cast<unsigned long>(s.foreign_packets), static_cast<unsigned long>(s.tx_success),
        static_cast<unsigned long>(s.tx_failure), static_cast<unsigned long>(s.tx_skipped));
    return row.ok && line(System, row.text);
}

bool Session::flush()
{
    if (file_ && dirty_) {
        if (!synchronize(file_)) return false;
        dirty_=false;
    }
    return true;
}

void Session::close()
{
    if (file_) fclose(file_);
    file_=nullptr;
    dirty_=false;
}
}
