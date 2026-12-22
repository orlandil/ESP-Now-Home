// Configurazione di LVGL 9 per il firmware "hmi" (quello che manca prende i valori di lv_conf_internal.h).
#pragma once
#define LV_CONF_H   // LVGL controlla che lv_conf.h sia stato incluso

#define LV_COLOR_DEPTH 16

// memoria: malloc del sistema (oltre 16 KB va da sola in PSRAM)
#define LV_USE_STDLIB_MALLOC    LV_STDLIB_CUSTOM  // lv_mem_psram.c: oggetti, font e livelli in PSRAM
#define LV_USE_STDLIB_STRING    LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF   LV_STDLIB_CLIB

#define LV_USE_OS   LV_OS_NONE      // LVGL si tocca solo dal loop()
#define LV_DEF_REFR_PERIOD  20

#define LV_USE_LOG 0                // 1 per le prove: tiny_ttf scrive "cache not allocated" per ogni carattere
                                    // che manca in un font e passa al successivo (normale con le icone)
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 0             // va su Serial con lv_log_register_print_cb()

// testo e icone: TTF ridotti (font_data.h) disegnati a qualsiasi grandezza
#define LV_USE_TINY_TTF 1
#define LV_TINY_TTF_FILE_SUPPORT 0
#define LV_TINY_TTF_CACHE_GLYPH_CNT 128

// Montserrat solo per i simboli interni di LVGL (tastiera, liste), come riserva dei TTF
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_DEFAULT &lv_font_montserrat_20

// foto delle telecamere: le decodifica foto.cpp con esp_jpeg (direttamente in RGB565), non LVGL

// codici QR della configurazione dal telefono e dell'etichetta (configura.cpp, telefono.cpp)
#define LV_USE_QRCODE 1

#define LV_USE_PERF_MONITOR 0
#define LV_USE_SYSMON 0
