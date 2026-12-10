#include "tls_turno.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <esp_tls.h>
#include <mbedtls/platform.h>

static SemaphoreHandle_t turno;
static std::atomic<int> inAttesa{0};

// memoria di mbedTLS: PSRAM, e solo se manca quella interna
static void* tlsCalloc(size_t n, size_t dim) {
  void* p = heap_caps_calloc(n, dim, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : heap_caps_calloc(n, dim, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

void tlsTurnoBegin() {
  if (!turno) turno = xSemaphoreCreateMutex();
  mbedtls_platform_set_calloc_free(tlsCalloc, heap_caps_free);
}

const char* tlsErrore(esp_http_client_handle_t h, esp_err_t err, char* buf, size_t max) {
  int codice = 0, flag = 0;
  esp_err_t tls = h ? esp_http_client_get_and_clear_last_tls_error(h, &codice, &flag) : ESP_OK;
  const char* cosa = nullptr;
  switch (tls) {
    case ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME: cosa = "nome del server non trovato (DNS)"; break;
    case ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST:  cosa = "connessione al server non riuscita"; break;
    case ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT:      cosa = "il server non risponde (timeout)"; break;
    case ESP_ERR_ESP_TLS_CANNOT_CREATE_SOCKET:    cosa = "nessun socket libero"; break;
    case ESP_ERR_MBEDTLS_SSL_SETUP_FAILED:        cosa = "memoria per il TLS esaurita"; break;
    case ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED:    cosa = "TLS non riuscito"; break;
    case ESP_ERR_MBEDTLS_X509_CRT_PARSE_FAILED:
    case ESP_ERR_ESP_TLS_SERVER_HANDSHAKE_TIMEOUT: cosa = "TLS non riuscito"; break;
    default: break;
  }
  if (cosa && codice) snprintf(buf, max, "%s, -0x%X", cosa, (unsigned)-codice);
  else if (cosa) strlcpy(buf, cosa, max);
  else if (tls != ESP_OK) strlcpy(buf, esp_err_to_name(tls), max);
  else strlcpy(buf, esp_err_to_name(err), max);
  return buf;
}

bool tlsPrendi(uint32_t attesaMs) {
  if (!turno) return false;
  inAttesa++;
  bool ok = xSemaphoreTake(turno, pdMS_TO_TICKS(attesaMs)) == pdTRUE;
  inAttesa--;
  return ok;
}

void tlsLascia() { if (turno) xSemaphoreGive(turno); }

bool tlsQualcunoAspetta() { return inAttesa > 0; }
