#include "serial_monitor.h"
#include "diagnostic_payload.h"
#include "rear_sensor_payload.h"
#include "calibration_payload.h"
#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct {char *text;size_t capacity,used;bool ok;} Json;
static void put(Json *w,const char *format,...)
{
    if(!w->ok)return;
    va_list args;va_start(args,format);
    int n=vsnprintf(w->text+w->used,w->capacity-w->used,format,args);va_end(args);
    if(n<0||(size_t)n>=w->capacity-w->used){w->ok=false;return;}
    w->used+=(size_t)n;
}
static void number(Json *w,const char *name,double value,bool comma)
{
    put(w,"%s\"%s\":",comma?",":"",name);
    if(isfinite(value))put(w,"%.12g",value);else put(w,"null");
}
static void calibration_node_json(Json *w,const CalibrationNode *n)
{
    put(w,"{\"state\":%u,\"reason\":%u,\"last_reset_reason\":%u,\"samples\":%" PRIu32
        ",\"window_ms\":%" PRIu32 ",\"resets\":%" PRIu32,n->state,n->reason,n->last_reset_reason,n->samples,n->window_ms,n->resets);
    number(w,"roll_zero_deg",n->state==2?n->roll_zero_deg:NAN,true);
    number(w,"pitch_zero_deg",n->state==2?n->pitch_zero_deg:NAN,true);put(w,"}");
}
bool master_serial_format(const master_serial_record_t *r,char *text,size_t capacity)
{
    if(!r||!text||!capacity)return false;
    text[0]=0;if(r->received_us<0)return false;
    Json w={text,capacity,0,true};
    put(&w,"{\"received_us\":%" PRId64 ",\"tipo\":",r->received_us);
    if(r->kind==MASTER_SERIAL_DIAGNOSTIC){
        DiagnosticPayload p;
        if(!diagnostic_decode(r->data,r->length,&p))return false;
        const MasterTelemetryPayload *t=&p.telemetry;
        put(&w,"\"diagnostico\",\"boot_id\":%" PRIu32 ",\"sequence\":%" PRIu32 ",\"master_us\":%" PRId64
            ",\"risk\":%u,\"sensor_quality\":%u,\"utc_valid\":%u,\"utc\":[%u,%u,%u,%u,%u,%u]",
            p.boot_id,p.sequence,p.master_us,t->current_risk_state,t->sensor_quality,t->gps_time_valid,
            t->utc_year,t->utc_month,t->utc_day,t->utc_hour,t->utc_min,t->utc_sec);
#define TELEMETRY(field) number(&w,#field,t->field,true)
        TELEMETRY(speed_kmh);TELEMETRY(ltr_signed);TELEMETRY(ltr_abs);TELEMETRY(ltr_predicted);
        TELEMETRY(ay_effective_ms2);TELEMETRY(roll_avg_deg);TELEMETRY(pitch_avg_deg);TELEMETRY(water_level_pct);
#undef TELEMETRY
        put(&w,",\"front_calibration\":%u,\"rear_calibration\":%u,\"result_flags\":%u,\"stationary_ms\":%" PRIu32
            ",\"imu_frontal\":{\"sample_us\":%" PRId64 ",\"flags\":%u",p.front_calibration,p.rear_calibration,p.result_flags,p.stationary_ms,p.imu.sample_us,p.imu.flags);
#define IMU(field) number(&w,#field,p.imu.field,true)
        IMU(roll_deg);IMU(pitch_deg);IMU(yaw_deg);IMU(ax);IMU(ay);IMU(az);IMU(gx);IMU(gy);IMU(gz);
#undef IMU
        put(&w,"},\"gps\":{\"rmc_received_us\":%" PRId64 ",\"gga_received_us\":%" PRId64
            ",\"rmc_time_ms\":%" PRIu32 ",\"gga_time_ms\":%" PRIu32,p.gps.rmc_received_us,p.gps.gga_received_us,p.gps.rmc_time_ms,p.gps.gga_time_ms);
#define GPS(field) number(&w,#field,p.gps.field,true)
        GPS(latitude_deg);GPS(longitude_deg);GPS(speed_kmh);GPS(hdop);
#undef GPS
        put(&w,",\"rmc_age_ms\":%" PRIu32 ",\"gga_age_ms\":%" PRIu32 ",\"epoch_skew_ms\":%" PRIu32
            ",\"satellites\":%u,\"fix_quality\":%u,\"validation_state\":%u,\"flags\":%u},\"resultados\":{",
            p.gps.rmc_age_ms,p.gps.gga_age_ms,p.gps.epoch_skew_ms,p.gps.satellites,p.gps.fix_quality,p.gps.validation_state,p.gps.flags);
        number(&w,"front_roll_deg",p.results.front_roll_deg,false);
#define RESULT(field) number(&w,#field,p.results.field,true)
        RESULT(front_pitch_deg);RESULT(rear_roll_deg);RESULT(rear_pitch_deg);RESULT(front_ay);RESULT(rear_ay);
        RESULT(ltr_static);RESULT(ltr_dynamic);RESULT(bank_deg);RESULT(suspension_deg);RESULT(pitch_ltr);
        RESULT(predicted_pitch_ltr);RESULT(max_safe_speed_kmh);RESULT(min_turn_radius_m);RESULT(critical_ltr_threshold);
        RESULT(water_cm);RESULT(water_gallons);
#undef RESULT
        put(&w,"}");
    }else if(r->kind==MASTER_SERIAL_REAR||r->kind==MASTER_SERIAL_LEGACY){
        TankPayload sample;RearSensorPayload p={0};
        if(r->kind==MASTER_SERIAL_REAR){
            if(!rear_sensor_decode(r->data,r->length,&p))return false;
            sample=p.sample;
            put(&w,"\"imu_trasera\",\"boot_id\":%" PRIu32 ",\"sequence\":%" PRIu32 ",\"sent_us\":%" PRId64
                ",\"orientation_us\":%" PRId64 ",\"acceleration_us\":%" PRId64,p.boot_id,p.sequence,p.sent_us,p.orientation_us,p.acceleration_us);
            number(&w,"ax",p.ax,true);number(&w,"az",p.az,true);
        }else{
            if(r->length!=sizeof(sample))return false;
            memcpy(&sample,r->data,sizeof(sample));put(&w,"\"imu_trasera_legacy\"");
        }
        put(&w,",\"flags\":%u",sample.sensor_status_flags);
        number(&w,"roll_deg",sample.roll_1,true);number(&w,"pitch_deg",sample.pitch_1,true);
        number(&w,"ay",sample.ay_1,true);number(&w,"water_reading",sample.water_level,true);
    }else if(r->kind==MASTER_SERIAL_CALIBRATION){
        CalibrationPayload p;
        if(!calibration_decode(r->data,r->length,&p))return false;
        put(&w,"\"calibracion\",\"boot_id\":%" PRIu32 ",\"epoch\":%" PRIu32 ",\"master_us\":%" PRId64
            ",\"gps_state\":%u,\"rear_timestamped\":%u,\"rear_restart_hold\":%u,\"config_valid\":%u,\"frontal\":",
            p.boot_id,p.epoch,p.master_us,p.gps_state,p.rear_timestamped,p.rear_restart_hold,p.config_valid);
        calibration_node_json(&w,&p.front);put(&w,",\"trasera\":");calibration_node_json(&w,&p.rear);
    }else return false;
    put(&w,"}");if(!w.ok)text[0]=0;return w.ok;
}

#ifdef ESP_PLATFORM
#include "node_runtime_config.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
static QueueHandle_t serial_queue;
static uint32_t serial_dropped,serial_errors;
static void serial_task(void *arg)
{
    (void)arg;int64_t last_status=0;
    while(true){
        master_serial_record_t record;char line[4096];
        if(xQueueReceive(serial_queue,&record,pdMS_TO_TICKS(100))==pdTRUE){
            if(!master_serial_format(&record,line,sizeof(line))||printf("@MASTER %s\n",line)<0)
                __atomic_add_fetch(&serial_errors,1U,__ATOMIC_RELAXED);
        }
        const int64_t now=esp_timer_get_time();
        if(now-last_status>=2000000){
            printf("@MASTER {\"tipo\":\"monitor\",\"received_us\":%" PRId64 ",\"dropped\":%" PRIu32 ",\"errors\":%" PRIu32 "}\n",
                now,__atomic_load_n(&serial_dropped,__ATOMIC_RELAXED),__atomic_load_n(&serial_errors,__ATOMIC_RELAXED));
            last_status=now;
        }
    }
}
int master_serial_start(void)
{
    if(!CONFIG_CISTABLE_MASTER_SERIAL_ENABLED)return ESP_OK;
    if(serial_queue)return ESP_ERR_INVALID_STATE;
    serial_queue=xQueueCreate(32,sizeof(master_serial_record_t));
    if(!serial_queue)return ESP_ERR_NO_MEM;
    if(xTaskCreate(serial_task,"master_serial",8192,NULL,1,NULL)!=pdPASS){
        vQueueDelete(serial_queue);serial_queue=NULL;return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
bool master_serial_ready(void){return serial_queue!=NULL;}
/* Selección de menuconfig: cada tipo de línea @MASTER se puede omitir. */
static bool kind_enabled(unsigned kind)
{
    switch(kind){
    case MASTER_SERIAL_DIAGNOSTIC:return CONFIG_CISTABLE_MASTER_SERIAL_DIAGNOSTIC;
    case MASTER_SERIAL_REAR:case MASTER_SERIAL_LEGACY:return CONFIG_CISTABLE_MASTER_SERIAL_REAR;
    case MASTER_SERIAL_CALIBRATION:return CONFIG_CISTABLE_MASTER_SERIAL_CALIBRATION;
    default:return true;
    }
}
void master_serial_submit(unsigned kind,int64_t now,const void *data,size_t length)
{
    if(!serial_queue||!kind_enabled(kind))return;
    master_serial_record_t record={0};
    if(!data||length>sizeof(record.data)||now<0){__atomic_add_fetch(&serial_errors,1U,__ATOMIC_RELAXED);return;}
    record.kind=(uint8_t)kind;record.received_us=now;record.length=(uint16_t)length;memcpy(record.data,data,length);
    if(xQueueSend(serial_queue,&record,0)!=pdTRUE)__atomic_add_fetch(&serial_dropped,1U,__ATOMIC_RELAXED);
}
#endif
