// Collegamento USB con la stampante (vedi usb.h).
// Usa il driver host USB di Espressif (CDC-ACM + convertitori CH34x/CP210x/FTDI) attraverso la
// libreria esp32-usb-serial di Luc Lebosse (lib/esp32-usb-serial).
#include "usb.h"
#include <memory>
#include <freertos/stream_buffer.h>
#include "esp32_usb_serial.h"

#define USB_RX_BUFFER 8192   // ciò che arriva in attesa che loop() lo legga
#define USB_IN_BUF    512    // buffer del driver in ricezione
#define USB_OUT_BUF   256    // e in trasmissione

static StreamBufferHandle_t rxBuf = nullptr;
static SemaphoreHandle_t staccata = nullptr;    // il driver segnala che il cavo si è staccato
static SemaphoreHandle_t mutex = nullptr;       // protegge vcp tra il task e loop()
static std::unique_ptr<CdcAcmDevice> vcp;
static volatile bool collegata = false;
static volatile uint32_t persi = 0;
static uint16_t vid = 0, pid = 0;

// Dati in arrivo (dal task del driver USB): nel buffer, senza aspettare
static bool rxCallback(const uint8_t *data, size_t len, void *arg) {
  size_t messi = xStreamBufferSend(rxBuf, data, len, 0);
  if (messi < len) persi += len - messi;
  return true;
}

static void eventoCallback(const cdc_acm_host_dev_event_data_t *ev, void *arg) {
  if (ev->type == CDC_ACM_HOST_DEVICE_DISCONNECTED) {
    collegata = false;
    xSemaphoreGive(staccata);
  }
}

// Task: aspetta un convertitore, lo apre a 115200 8N1, poi aspetta che si stacchi
static void taskCollegamento(void *) {
  for (;;) {
    const cdc_acm_host_device_config_t cfg = {
        .connection_timeout_ms = 1000,
        .out_buffer_size = USB_OUT_BUF,
        .in_buffer_size = USB_IN_BUF,
        .event_cb = eventoCallback,
        .data_cb = rxCallback,
        .user_arg = nullptr,
    };
    CdcAcmDevice *d = esp_usb::VCP::open(&cfg);
    if (!d) {
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    cdc_acm_line_coding_t lc = {
        .dwDTERate = USB_BAUD, .bCharFormat = 0, .bParityType = 0, .bDataBits = 8};
    vTaskDelay(pdMS_TO_TICKS(10));
    if (d->line_coding_set(&lc) != ESP_OK) {
      delete d;
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    // DTR e RTS attivi come fa un PC (provato: la V3 SE non si riavvia)
    d->set_control_line_state(true, true);
    xSemaphoreTake(mutex, portMAX_DELAY);
    vcp.reset(d);
    vid = esp_usb::getVID();
    pid = esp_usb::getPID();
    xStreamBufferReset(rxBuf);
    collegata = true;
    xSemaphoreGive(mutex);

    xSemaphoreTake(staccata, portMAX_DELAY);   // fino a quando si stacca

    xSemaphoreTake(mutex, portMAX_DELAY);
    collegata = false;
    vcp.reset();
    vid = pid = 0;
    xSemaphoreGive(mutex);
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void usbAvvia() {
  rxBuf = xStreamBufferCreate(USB_RX_BUFFER, 1);
  staccata = xSemaphoreCreateBinary();
  mutex = xSemaphoreCreateMutex();
  if (usb_serial_init() != ESP_OK || usb_serial_create_task() != ESP_OK) return;
  xTaskCreate(taskCollegamento, "usb_coll", 4096, nullptr, 5, nullptr);
}

bool usbCollegata() { return collegata; }
uint16_t usbVid() { return vid; }
uint16_t usbPid() { return pid; }
uint32_t usbPersi() { return persi; }

bool usbInvia(const char *dati, size_t n) {
  if (!collegata || !n) return false;
  bool ok = false;
  xSemaphoreTake(mutex, portMAX_DELAY);
  if (vcp && collegata) ok = vcp->tx_blocking((uint8_t *)dati, n, 200) == ESP_OK;
  xSemaphoreGive(mutex);
  return ok;
}

size_t usbRicevi(uint8_t *buf, size_t max) {
  if (!rxBuf) return 0;
  return xStreamBufferReceive(rxBuf, buf, max, 0);
}
