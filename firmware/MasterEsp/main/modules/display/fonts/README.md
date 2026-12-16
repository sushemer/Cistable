# Caracteres españoles para la LCD

Las fuentes añaden `¡¿ÁÉÍÓÚÜÑáéíóúüñ` de Montserrat-Medium. Para ASCII y
símbolos usan como respaldo las fuentes de LVGL de 20 y 36 px. Así se
mantienen tamaño, línea base y aspecto sin duplicar todos los caracteres.

Se generan con `tools/generar_fuentes_es.py --converter RUTA/lv_font_conv.js`
y [`lv_font_conv`](https://github.com/lvgl/lv_font_conv) 1.5.3. El TTF original forma parte de LVGL, en
`scripts/built_in_font/Montserrat-Medium.ttf`. Los dos C generados se compilan
directamente; no se necesita Node para compilar el firmware.

La licencia SIL Open Font License 1.1 de Montserrat se incluye en `OFL.txt`.
