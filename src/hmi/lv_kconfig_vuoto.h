// Vuoto apposta: senza, lv_conf_kconfig.h di LVGL include esp_attr.h di ESP-IDF anche nei file assembler di LVGL
// (con IDF 6.1 non compilano). Indicato con -DLV_CONF_KCONFIG_EXTERNAL_INCLUDE in platformio.ini.
#pragma once
