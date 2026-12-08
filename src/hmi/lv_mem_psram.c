// Memoria di LVGL in PSRAM (LV_STDLIB_CUSTOM in lv_conf.h).
// Con la malloc normale gli oggetti piccoli finiscono nella RAM interna: aprendo e scorrendo le schermate (livelli
// di disegno, cache dei font) la riempivano, il WiFi si fermava e il primo malloc dello stack di rete faceva abort().
// La RAM interna resta al WiFi, ai due buffer di disegno e al bounce buffer dello schermo.
#include "lvgl.h"
#include <esp_heap_caps.h>

#define CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

void lv_mem_init(void) {}
void lv_mem_deinit(void) {}
lv_mem_pool_t lv_mem_add_pool(void* mem, size_t bytes) { (void)mem; (void)bytes; return NULL; }
void lv_mem_remove_pool(lv_mem_pool_t pool) { (void)pool; }

void* lv_malloc_core(size_t size) {
  void* p = heap_caps_malloc(size, CAPS);
  return p ? p : heap_caps_malloc(size, MALLOC_CAP_8BIT);  // PSRAM piena: ripiego sulla interna
}
void* lv_realloc_core(void* p, size_t new_size) {
  void* q = heap_caps_realloc(p, new_size, CAPS);
  return q ? q : heap_caps_realloc(p, new_size, MALLOC_CAP_8BIT);
}
void lv_free_core(void* p) { heap_caps_free(p); }

void lv_mem_monitor_core(lv_mem_monitor_t* mon) {
  lv_memzero(mon, sizeof(*mon));
  mon->total_size = heap_caps_get_total_size(CAPS);
  mon->free_size = heap_caps_get_free_size(CAPS);
  mon->free_biggest_size = heap_caps_get_largest_free_block(CAPS);
  mon->used_pct = mon->total_size ? 100 - (uint8_t)(mon->free_size * 100 / mon->total_size) : 0;
}
lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }
