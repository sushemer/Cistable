#include "interface.h"

#include <math.h>
#include <stdio.h>
#include "diagnostic_payload.h"
#include "startup_calibration.h"
#include "driver/gpio.h"
#include "recursos/camiones.h"
#include "fonts/cisterna_fonts.h"
#include "component_status.h"
#include "recursos/component_icons.h"
#include "cisterna_parameters.h"
#include "esp_timer.h"

#include "node_board.h"
#define TRUCK_SELECT_BUTTON_GPIO ((gpio_num_t)NODE_BUTTON)

static lv_obj_t *s_risk_panel;
static lv_obj_t *s_risk_text;
static lv_obj_t *s_speed_text;
static lv_obj_t *s_status_text;
static lv_obj_t *s_quality_symbol;
static lv_obj_t *s_component_icons[COMPONENT_COUNT];
static lv_obj_t *s_truck_small;
static lv_obj_t *s_truck_large;
static unsigned s_selected_truck = CISTERNA_SELECTED_VEHICLE;
static int64_t s_button_pressed_us;
static bool s_button_fired;

#define RISK_FONT (&cisterna_font_es_36)
#define SPEED_FONT (&cisterna_font_es_20)
#if LV_FONT_MONTSERRAT_20
#define QUALITY_FONT (&lv_font_montserrat_20)
#else
#define QUALITY_FONT LV_FONT_DEFAULT
#endif

/* Respaldo para la vista previa en PC; ESP-IDF usa los valores de menuconfig. */
#ifndef CONFIG_CISTERNA_LCD_SAFE_COLOR
#define CONFIG_CISTERNA_LCD_SAFE_COLOR 0x00A63E
#endif
#ifndef CONFIG_CISTERNA_LCD_SAFE_TEXT_COLOR
#define CONFIG_CISTERNA_LCD_SAFE_TEXT_COLOR 0xFFFFFF
#endif
#ifndef CONFIG_CISTERNA_LCD_CAUTION_COLOR
#define CONFIG_CISTERNA_LCD_CAUTION_COLOR 0xFFB000
#endif
#ifndef CONFIG_CISTERNA_LCD_CAUTION_TEXT_COLOR
#define CONFIG_CISTERNA_LCD_CAUTION_TEXT_COLOR 0x000000
#endif
#ifndef CONFIG_CISTERNA_LCD_DANGER_COLOR
#define CONFIG_CISTERNA_LCD_DANGER_COLOR 0xD50000
#endif
#ifndef CONFIG_CISTERNA_LCD_DANGER_TEXT_COLOR
#define CONFIG_CISTERNA_LCD_DANGER_TEXT_COLOR 0xFFFFFF
#endif
#ifndef CONFIG_CISTERNA_LCD_NO_DATA_COLOR
#define CONFIG_CISTERNA_LCD_NO_DATA_COLOR 0x454B50
#endif
#ifndef CONFIG_CISTERNA_LCD_NO_DATA_TEXT_COLOR
#define CONFIG_CISTERNA_LCD_NO_DATA_TEXT_COLOR 0xFFFFFF
#endif
#ifndef CONFIG_CISTERNA_LCD_BACKGROUND_COLOR
#define CONFIG_CISTERNA_LCD_BACKGROUND_COLOR 0x000000
#endif

#define LCD_COLOR_VALID(value) ((value) >= 0 && (value) <= 0xFFFFFF)
#if !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_SAFE_COLOR) || \
    !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_SAFE_TEXT_COLOR) || \
    !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_CAUTION_COLOR) || \
    !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_CAUTION_TEXT_COLOR) || \
    !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_DANGER_COLOR) || \
    !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_DANGER_TEXT_COLOR) || \
    !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_NO_DATA_COLOR) || \
    !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_NO_DATA_TEXT_COLOR) || \
    !LCD_COLOR_VALID(CONFIG_CISTERNA_LCD_BACKGROUND_COLOR)
#error "Pantalla: los colores RGB deben estar entre 0x000000 y 0xFFFFFF"
#endif
#undef LCD_COLOR_VALID

#define LCD_RGB(value) LV_COLOR_MAKE(((value) >> 16) & 0xFF, ((value) >> 8) & 0xFF, (value) & 0xFF)
static const lv_color_t COLOR_SAFE = LCD_RGB(CONFIG_CISTERNA_LCD_SAFE_COLOR);
static const lv_color_t COLOR_CAUTION = LCD_RGB(CONFIG_CISTERNA_LCD_CAUTION_COLOR);
static const lv_color_t COLOR_DANGER = LCD_RGB(CONFIG_CISTERNA_LCD_DANGER_COLOR);
static const lv_color_t COLOR_NO_DATA = LCD_RGB(CONFIG_CISTERNA_LCD_NO_DATA_COLOR);
static const lv_color_t COLOR_BACKGROUND = LCD_RGB(CONFIG_CISTERNA_LCD_BACKGROUND_COLOR);
static const lv_color_t TEXT_SAFE = LCD_RGB(CONFIG_CISTERNA_LCD_SAFE_TEXT_COLOR);
static const lv_color_t TEXT_CAUTION = LCD_RGB(CONFIG_CISTERNA_LCD_CAUTION_TEXT_COLOR);
static const lv_color_t TEXT_DANGER = LCD_RGB(CONFIG_CISTERNA_LCD_DANGER_TEXT_COLOR);
static const lv_color_t TEXT_NO_DATA = LCD_RGB(CONFIG_CISTERNA_LCD_NO_DATA_TEXT_COLOR);
#undef LCD_RGB

static void update_component_icons(const display_telemetry_t *telemetry, lv_color_t color)
{
    unsigned shown = 0;
    for (unsigned k = COMPONENT_COUNT; k > 0; --k) {
        const unsigned i = k - 1;
        lv_obj_set_style_image_recolor(s_component_icons[i], color, 0);
        if (component_icon_visible(i, telemetry)) {
            lv_obj_align(s_component_icons[i], LV_ALIGN_TOP_RIGHT, -12 - (int)shown * 30, 12);
            lv_obj_remove_flag(s_component_icons[i], LV_OBJ_FLAG_HIDDEN);
            ++shown;
        } else lv_obj_add_flag(s_component_icons[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void create_component_icons(void)
{
    const lv_image_dsc_t *icons[] = { &component_gps, &component_imu_front, &component_link, &component_imu_rear };
    for (unsigned i = 0; i < COMPONENT_COUNT; ++i) {
        s_component_icons[i] = lv_image_create(s_risk_panel);
        lv_image_set_src(s_component_icons[i], icons[i]);
        lv_obj_set_style_image_recolor_opa(s_component_icons[i], LV_OPA_COVER, 0);
    }
    update_component_icons(NULL, TEXT_NO_DATA);
}

static void apply_truck_selection(void)
{
    const bool small_selected = s_selected_truck == 0U;
    if (small_selected) {
        lv_obj_remove_flag(s_truck_small, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_truck_large, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_truck_small, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_truck_large, LV_OBJ_FLAG_HIDDEN);
    }
}

static void select_next_truck(void)
{
    /* La próxima instantánea actualizará imagen y riesgo con el mismo perfil. */
    (void)telemetry_select_vehicle_profile((s_selected_truck + 1U) % 2U);
}

void interface_poll_truck_button(void)
{
    if (NODE_BUTTON < 0) return;
    const bool pressed = gpio_get_level(TRUCK_SELECT_BUTTON_GPIO) == 0;
    const int64_t now_us = esp_timer_get_time();
    if (!pressed) {
        s_button_pressed_us = 0;
        s_button_fired = false;
    } else if (s_button_pressed_us == 0) {
        s_button_pressed_us = now_us;
    } else if (!s_button_fired && now_us >= s_button_pressed_us &&
               now_us - s_button_pressed_us >= (int64_t)CONFIG_CISTABLE_BUTTON_HOLD_MS * 1000LL) {
        s_button_fired = true;
        select_next_truck();
    }
}

void interface_init(lv_display_t *display)
{
    s_selected_truck = telemetry_vehicle_profile();
    lv_obj_t *screen = lv_display_get_screen_active(display);
    lv_obj_set_style_bg_color(screen, COLOR_BACKGROUND, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    gpio_config_t button_config = {
        .pin_bit_mask = 1ULL << (NODE_BUTTON < 0 ? 0 : NODE_BUTTON),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    if (NODE_BUTTON >= 0) ESP_ERROR_CHECK(gpio_config(&button_config));

    s_risk_panel = lv_obj_create(screen);
    lv_obj_remove_style_all(s_risk_panel);
    lv_obj_set_pos(s_risk_panel, 24, 24);
    lv_obj_set_size(s_risk_panel, 432, 272);
    lv_obj_set_style_bg_opa(s_risk_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_risk_panel, 12, 0);
    lv_obj_remove_flag(s_risk_panel, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    s_risk_text = lv_label_create(s_risk_panel);
    lv_obj_set_width(s_risk_text, 404);
    lv_obj_set_style_text_font(s_risk_text, RISK_FONT, 0);
    lv_obj_set_style_text_align(s_risk_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_risk_text, LV_ALIGN_TOP_MID, 0, 64);

    s_speed_text = lv_label_create(s_risk_panel);
    lv_obj_set_width(s_speed_text, 180);
    lv_obj_set_style_text_font(s_speed_text, SPEED_FONT, 0);
    lv_obj_set_style_text_align(s_speed_text, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(s_speed_text, LV_ALIGN_BOTTOM_RIGHT, -16, -12);
    lv_label_set_text(s_speed_text, "-- km/h");

    s_status_text = lv_label_create(s_risk_panel);
    lv_obj_set_width(s_status_text, 404);
    lv_obj_set_style_text_font(s_status_text, SPEED_FONT, 0);
    lv_obj_set_style_text_align(s_status_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_status_text, LV_ALIGN_TOP_MID, 0, 116);
    lv_label_set_text(s_status_text, "ESPERANDO SENSORES");

    s_quality_symbol = lv_label_create(s_risk_panel);
    lv_obj_set_width(s_quality_symbol, 28);
    lv_obj_set_style_text_font(s_quality_symbol, QUALITY_FONT, 0);
    lv_obj_set_style_text_align(s_quality_symbol, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_quality_symbol, LV_ALIGN_TOP_LEFT, 14, 12);
    lv_label_set_text(s_quality_symbol, LV_SYMBOL_WARNING);
    lv_obj_add_flag(s_quality_symbol, LV_OBJ_FLAG_HIDDEN);
    create_component_icons();

    s_truck_small = lv_image_create(s_risk_panel);
    lv_image_set_src(s_truck_small, &camion_pequeno);
    lv_obj_align(s_truck_small, LV_ALIGN_BOTTOM_LEFT, 12, -12);

    s_truck_large = lv_image_create(s_risk_panel);
    lv_image_set_src(s_truck_large, &camion_grande);
    lv_obj_align(s_truck_large, LV_ALIGN_BOTTOM_LEFT, 12, -12);

    lv_label_set_text(s_risk_text, "INICIANDO");
    lv_obj_set_style_bg_color(s_risk_panel, COLOR_NO_DATA, 0);
    lv_obj_set_style_text_color(s_risk_text, TEXT_NO_DATA, 0);
    lv_obj_set_style_text_color(s_speed_text, TEXT_NO_DATA, 0);
    lv_obj_set_style_text_color(s_status_text, TEXT_NO_DATA, 0);
    lv_obj_set_style_text_color(s_quality_symbol, TEXT_NO_DATA, 0);
    apply_truck_selection();
}

void interface_update(const gps_module_snapshot_t *gps,
                      const display_telemetry_t *telemetry)
{
    (void)gps; /* En marcha el GPS se representa con velocidad y calidad, sin pantalla propia. */
    if (telemetry == NULL) return;
    if (telemetry->vehicle_profile <= 1U) s_selected_truck = telemetry->vehicle_profile;
    const bool calibrated = telemetry->front_calibration == DIAG_CAL_READY &&
                            telemetry->rear_calibration == DIAG_CAL_READY;
    lv_color_t panel_color = COLOR_NO_DATA;
    lv_color_t text_color = TEXT_NO_DATA;
    const bool incomplete = !calibrated ||
        !telemetry->imu_local_ok || !telemetry->imu_local_complete || !telemetry->imu_remote_ok || !telemetry->rear_timestamped ||
        !telemetry->gps_fix_valid || !telemetry->speed_valid || !isfinite(telemetry->speed_kmh) ||
        telemetry->speed_simulated || !telemetry->water_ok || !isfinite(telemetry->water_percent) ||
        !telemetry->config_valid || telemetry->ltr_degraded || !isfinite(telemetry->ltr) ||
        !isfinite(telemetry->predicted_ltr) || telemetry->risk_state == MASTER_RISK_UNKNOWN;
    const char *status = "VIGILANDO";
    const char *notice = "";
    bool corner_warning = calibrated && incomplete;
    if (!calibrated) {
        const bool imu_motion=telemetry->front_calibration_reason==CAL_REASON_ACCELERATION ||
            telemetry->front_calibration_reason==CAL_REASON_GYRO || telemetry->rear_calibration_reason==CAL_REASON_ACCELERATION;
        status=!telemetry->imu_local_ok && !telemetry->imu_remote_ok ? "INICIANDO" : "CALIBRANDO";
        if ((telemetry->gps_fix_valid && telemetry->speed_valid && telemetry->speed_kmh>CISTERNA_CAL_MOVING_KMH) || imu_motion) {
            status="DETÉNGASE"; notice="PARA CALIBRAR";
        }
        else if (telemetry->rear_online && !telemetry->rear_timestamped) {
            status="REVISAR TRASERO"; notice="DATOS INCOMPATIBLES";
        }
        else if (telemetry->imu_local_ok && !telemetry->imu_remote_ok)
            notice=telemetry->rear_online ? "ESPERANDO IMU TRASERA" : "ESPERANDO NODO TRASERO";
        else if (!telemetry->imu_local_ok && telemetry->imu_remote_ok) notice="ESPERANDO IMU DELANTERA";
        else if (!telemetry->imu_local_ok && !telemetry->imu_remote_ok) notice="ESPERANDO SENSORES";
        else notice="MANTENER DETENIDO";
    }
    else if (!telemetry->imu_local_ok && !telemetry->imu_remote_ok) {
        status="SIN SENSORES"; notice="IMU DELANTERA Y TRASERA";
    }
    else if (telemetry->imu_local_ok || telemetry->imu_remote_ok) {
        switch (telemetry->risk_state) {
            case MASTER_RISK_RED:
                status = "PELIGRO"; panel_color = COLOR_DANGER; text_color = TEXT_DANGER;
                corner_warning = incomplete; break;
            case MASTER_RISK_YELLOW:
                status = "PRECAUCIÓN"; panel_color = COLOR_CAUTION; text_color = TEXT_CAUTION;
                corner_warning = incomplete; break;
            case MASTER_RISK_GREEN:
                if (!incomplete) { status = "SEGURO"; notice = ""; panel_color = COLOR_SAFE; text_color = TEXT_SAFE; }
                break;
            default: break;
        }
        if (telemetry->risk_state != MASTER_RISK_RED && telemetry->risk_state != MASTER_RISK_YELLOW) {
            if (!telemetry->imu_local_ok) { status="IMU SIN LECTURA"; notice="DELANTERA"; }
            else if (!telemetry->imu_remote_ok) {
                status=telemetry->rear_online ? "IMU SIN LECTURA" : "SIN ENLACE";
                notice=telemetry->rear_online ? "TRASERA" : "NODO TRASERO";
            }
            else if (!telemetry->rear_timestamped) { status="REVISAR TRASERO"; notice="DATOS INCOMPATIBLES"; }
            else if (!isfinite(telemetry->ltr) || !isfinite(telemetry->predicted_ltr)) {
                status="SIN MEDICIÓN"; notice="REVISAR SISTEMA";
            }
        }
    }
    char speed[32];
    if (telemetry->speed_valid && isfinite(telemetry->speed_kmh))
        snprintf(speed, sizeof(speed), "%.0f km/h",telemetry->speed_kmh);
    else snprintf(speed, sizeof(speed), "-- km/h");
    lv_label_set_text(s_speed_text, speed);
    lv_label_set_text(s_status_text, notice);
    if (corner_warning && !component_warning(telemetry)) lv_obj_remove_flag(s_quality_symbol, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_quality_symbol, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(s_risk_panel, panel_color, 0);
    lv_obj_set_style_text_color(s_risk_text, text_color, 0);
    lv_obj_set_style_text_color(s_speed_text, text_color, 0);
    lv_obj_set_style_text_color(s_status_text, text_color, 0);
    lv_obj_set_style_text_color(s_quality_symbol, text_color, 0);
    update_component_icons(telemetry, text_color);
    lv_label_set_text(s_risk_text, status);
    lv_obj_align(s_risk_text, LV_ALIGN_TOP_MID, 0, 64);
    apply_truck_selection();
}
