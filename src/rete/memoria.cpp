#include "memoria.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include "storico.h"

#define MEM_SOGLIA_KB  16      // RAM interna libera sotto cui si scrive un evento (una volta per accensione)
#define STACK_SOGLIA   512     // stack libero minimo di un task sotto cui si scrive un evento
#define MEM_AVVISO_KB  20      // RAM interna libera sotto cui, da almeno un minuto, la pagina mostra un avviso

static uint32_t bassaDa = 0;    // da quando la RAM interna è sotto MEM_AVVISO_KB (0 = non lo è)
static uint16_t bassaKb = 0;

uint16_t memoriaBassaKb() { return bassaKb; }

static const uint32_t CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

struct Task { char nome[configMAX_TASK_NAME_LEN]; uint32_t libero; };

// task con meno stack libero (il minimo da quando è partito); n = quanti
static int taskStretti(Task* out, int max) {
  UBaseType_t n = uxTaskGetNumberOfTasks();
  TaskStatus_t* t = (TaskStatus_t*)heap_caps_malloc(sizeof(TaskStatus_t) * (n + 4), MALLOC_CAP_SPIRAM);
  if (!t) return 0;
  n = uxTaskGetSystemState(t, n + 4, nullptr);
  int k = 0;
  for (UBaseType_t i = 0; i < n; i++) {
    if (!strncmp(t[i].pcTaskName, "IDLE", 4)) continue;   // del sistema: lo stack lo decide ESP-IDF, il minimo è normale
    uint32_t l = t[i].usStackHighWaterMark;   // in byte su ESP-IDF
    int pos = k;
    while (pos > 0 && out[pos - 1].libero > l) pos--;
    if (pos >= max) continue;
    if (k < max) k++;
    for (int j = k - 1; j > pos; j--) out[j] = out[j - 1];
    strlcpy(out[pos].nome, t[i].pcTaskName, sizeof(out[pos].nome));
    out[pos].libero = l;
  }
  free(t);
  return k;
}

void memoriaPoll() {
  static uint32_t ultimo = 0;
  static bool avvisataRam = false, avvisatoStack = false;
  if (millis() - ultimo < 10000) return;
  ultimo = millis();
  size_t ora = heap_caps_get_free_size(CAPS);
  if (ora < MEM_AVVISO_KB * 1024) {
    if (!bassaDa) bassaDa = millis() | 1;
    if (millis() - bassaDa >= 60000) bassaKb = ora / 1024 ? ora / 1024 : 1;
  } else {
    bassaDa = 0;
    bassaKb = 0;
  }
  size_t minimo = heap_caps_get_minimum_free_size(CAPS);
  if (!avvisataRam && minimo < MEM_SOGLIA_KB * 1024) {
    avvisataRam = true;
    char t[120];
    snprintf(t, sizeof(t), "memoria interna quasi esaurita: %u KB liberi al minimo (ora %u KB)",
             (unsigned)(minimo / 1024), (unsigned)(heap_caps_get_free_size(CAPS) / 1024));
    Serial.println(t);
    storicoEvento(EV_ERRORE, -1, t);
  }
  Task s[1];
  if (!avvisatoStack && taskStretti(s, 1) && s[0].libero < STACK_SOGLIA) {
    avvisatoStack = true;
    char t[120];
    snprintf(t, sizeof(t), "stack del task %s quasi esaurito: %u byte liberi", s[0].nome, (unsigned)s[0].libero);
    Serial.println(t);
    storicoEvento(EV_ERRORE, -1, t);
  }
}

void memoriaJson(JsonObject o) {
  o["heap"] = heap_caps_get_free_size(CAPS);                    // RAM interna libera adesso
  o["heapMin"] = heap_caps_get_minimum_free_size(CAPS);         // la più bassa dall'accensione
  o["heapMax"] = heap_caps_get_largest_free_block(CAPS);        // blocco interno più grande
  o["psram"] = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  Task s[8];
  int n = taskStretti(s, 8);
  JsonObject st = o["stack"].to<JsonObject>();   // gli 8 task con meno stack libero al minimo (byte)
  for (int i = 0; i < n; i++) st[(const char*)s[i].nome] = s[i].libero;
}

void memoriaStampa() {
  Serial.printf("RAM interna: %u KB liberi, minimo dall'accensione %u KB, blocco più grande %u KB\n",
                (unsigned)(heap_caps_get_free_size(CAPS) / 1024), (unsigned)(heap_caps_get_minimum_free_size(CAPS) / 1024),
                (unsigned)(heap_caps_get_largest_free_block(CAPS) / 1024));
  Serial.printf("PSRAM: %u KB liberi, minimo %u KB\n", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM) / 1024));
  Task s[24];
  int n = taskStretti(s, 24);
  Serial.println("Stack libero al minimo, per task:");
  for (int i = 0; i < n; i++) Serial.printf("  %-16s %6u byte\n", s[i].nome, (unsigned)s[i].libero);
}
