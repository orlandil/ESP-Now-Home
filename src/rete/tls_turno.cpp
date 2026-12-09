#include "tls_turno.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <atomic>

static SemaphoreHandle_t turno;
static std::atomic<int> inAttesa{0};

void tlsTurnoBegin() { if (!turno) turno = xSemaphoreCreateMutex(); }

bool tlsPrendi(uint32_t attesaMs) {
  if (!turno) return false;
  inAttesa++;
  bool ok = xSemaphoreTake(turno, pdMS_TO_TICKS(attesaMs)) == pdTRUE;
  inAttesa--;
  return ok;
}

void tlsLascia() { if (turno) xSemaphoreGive(turno); }

bool tlsQualcunoAspetta() { return inAttesa > 0; }
