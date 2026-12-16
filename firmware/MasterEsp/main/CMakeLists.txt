idf_component_register(
    SRCS "network_client.c" "main.c" "serial_monitor.c" "board_spi_pins.c" "modules/gps/gps_module.c" "modules/ltr/ltr_module.c"
         "modules/gps/driver/gps_data.c" "modules/gps/driver/gps_device.c"
         "modules/gps/driver/gps_nmea.c" "modules/gps/driver/gps_speed.c"
         "modules/gps/driver/gps_validation.c" "modules/gps/gps_imu_fusion.c"
         "modules/display/display_module.c"
         "modules/display/display_port.c" "modules/display/interface.c"
         "modules/display/fonts/cisterna_font_es_20.c"
         "modules/display/fonts/cisterna_font_es_36.c"
         "modules/display/recursos/camion_pequeno.c"
         "modules/display/recursos/camion_grande.c"
         "modules/display/recursos/component_icons.c"
         "modules/pendulum/pendulum_module.c"
         "modules/imu/imu_module.cpp"
    INCLUDE_DIRS "." "../../shared" "modules/gps" "modules/gps/driver" "modules/display"
                 "modules/ltr" "modules/pendulum"
    REQUIRES field_espnow imu_bno085 esp_timer esp_wifi esp_event esp_netif lwip
             driver lvgl esp_lcd_st7796 esp_hw_support
    PRIV_REQUIRES nvs_flash
)
