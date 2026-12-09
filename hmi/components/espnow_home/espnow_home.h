// ESP-NOW Home — componente ESPHome per l'HMI.
//
// Si collega al WebSocket dell'ESP rete (ws://host/ws, protocollo descritto in testa a src/rete/web.cpp),
// entra con il PIN senza creare un token ("session":false) e tiene in memoria il registro dei dispositivi.
// Tutto gira nel loop() di ESPHome (socket non bloccante): niente task in più, LVGL si tocca solo da qui.
//
// Per gli slot dell'HMI (hmi_slots.h) espone:
//   - elenchi "nomi\n..." e "id\n..." dei comandi (relè) e dei sensori, nel formato dei roller LVGL;
//     id = "enh:<nodo>/<canale>" per i relè, "enh:<nodo>/t|h|b" per temperatura, umidità, contatto/PIR,
//     "enh:<nodo>/press|lux|co2|sound|gas|temp2" per le altre misure del nodo "sensori"
//   - state_of(id): "on" / "off" / "unavailable" per i relè, testo pronto ("21.4 °C", "Aperto") per i sensori
//   - toggle(id)
// Abbinamento dal display: pair_start(), pair_options(), pair_accept().
// Campanello: on_ring(url, name) quando suonano (evento "ring" dell'ESP rete).
// Audio del campanello (opzionale, pages/espnow_home_audio.yaml): audio_listen() fa sentire il microfono del
// campanello sull'altoparlante del pannello, audio_talk() manda il microfono del pannello al campanello.
// Frame binari del WebSocket: [tipo, id basso, id alto, PCM 16 bit LE mono 16 kHz], 2 = dal campanello,
// 1 = verso il campanello. Il pannello non cancella l'eco: mentre si parla l'altoparlante tace (a turno);
// il campanello invece la cancella, quindi chi è alla porta può parlare sopra.
// Relè del pannello (opzionale): dispositivo WiFi di ESP-NOW Home (comandi "dev_*" del WebSocket).
#pragma once

#include "esphome/core/defines.h"
#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"
#include "esphome/components/switch/switch.h"
#ifdef USE_ESPNOW_HOME_MIC
#include "esphome/components/microphone/microphone_source.h"
#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>
#endif
#ifdef USE_ESPNOW_HOME_SPEAKER
#include "esphome/components/speaker/speaker.h"
#endif

#include <cmath>
#include <string>
#include <vector>

namespace esphome::espnow_home {

struct EnhNode {
  uint16_t id = 0;
  std::string name, room;
  uint8_t type = 0, channels = 1;
  bool online = false, battery = false, wifi = false;
  bool has_relay = false;
  uint8_t mask = 0;
  bool has_th = false;
  float temp = 0, hum = 0;
  // nodo "sensori" (tipo 6): misure per chiave ("temp", "hum", "press", "lux", "co2", "sound", "gas", "temp2");
  // NAN = misura nota ma non ancora letta dopo un riavvio dell'ESP rete
  std::vector<std::pair<std::string, float>> meas;
  // motore (tipo 7): posizione 0-100 (-1 = non nota), 0 fermo / 1 apre / 2 chiude
  int pos = -1;
  uint8_t moving = 0;
  // termostato (tipo 8): interruttore = automatico/spento; temperatura del sensore scelto (NAN = non disponibile)
  bool has_thermo = false, thermo_relay = false, thermo_cool = false;
  float thermo_temp = NAN, thermo_set = NAN;
  bool has_bin = false, active = false;
  uint16_t batt = 0;
  std::string ip, cam_key;  // dispositivi WiFi / telecamere
};

struct EnhCand {
  int n;                 // numero per il comando "accept"
  std::string mac, type, known;
  int channels, rssi;
};

class EspNowHome : public Component {
 public:
  void set_host(const std::string &h) { this->host_ = h; }
  void set_port(uint16_t p) { this->port_ = p; }
  void set_pin(const std::string &p) { this->pin_ = p; }
  void set_relay(switch_::Switch *s) { this->relay_ = s; }
#ifdef USE_ESPNOW_HOME_MIC
  void set_microphone(microphone::MicrophoneSource *m) { this->mic_ = m; }
#endif
#ifdef USE_ESPNOW_HOME_SPEAKER
  void set_speaker(speaker::Speaker *s) { this->spk_ = s; }
#endif

  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  // ---- stato ----
  bool is_connected() const { return this->authed_; }
  const std::vector<EnhNode> &nodes() const { return this->nodes_; }
  const EnhNode *node(uint16_t id) const;
  const EnhNode *node_by_name(const std::string &name) const;

  // ---- slot ----
  const std::string &toggle_names() const { return this->toggle_names_; }
  const std::string &toggle_ids() const { return this->toggle_ids_; }
  const std::string &sensor_names() const { return this->sensor_names_; }
  const std::string &sensor_ids() const { return this->sensor_ids_; }
  const std::string &camera_names() const { return this->camera_names_; }
  const std::string &camera_ids() const { return this->camera_ids_; }
  // "enh:7/c" -> "http://192.168.1.50/foto.jpg?k=..." ("" se la telecamera non è collegata)
  std::string camera_url(const std::string &entity) const;
  std::string state_of(const std::string &entity) const;
  bool toggle(const std::string &entity);

  // ---- abbinamento ----
  bool pair_is_open() const;
  int pair_seconds_left() const;
  const std::vector<EnhCand> &candidates() const { return this->cands_; }
  std::string pair_options() const;  // per un roller, una riga per dispositivo trovato
  void pair_start();
  void pair_stop();
  bool pair_accept(int index, const std::string &name, const std::string &room);

  // ultimo messaggio dell'ESP rete ("Luce abbinato", "PIN errato", ...)
  const std::string &last_message() const { return this->last_msg_; }
  bool last_message_error() const { return this->last_msg_error_; }
  uint32_t message_count() const { return this->msg_count_; }

  // relè del pannello
  uint16_t relay_id() const { return this->dev_id_; }

  // ---- campanello ----
  uint16_t ring_id() const { return this->ring_id_; }  // ultimo campanello che ha suonato (0 = nessuno)
  // chiamata presa da questo pannello: le altre postazioni chiudono la loro finestra (anche audio_listen/audio_talk
  // la prendono). id 0 = l'ultimo che ha suonato
  void ring_ack(uint16_t id = 0);
  // Audio: senza microfono/altoparlante configurati le funzioni non fanno nulla (has_*() = false).
  bool has_speaker() const;
  bool has_microphone() const;
  // id = campanello (0 = l'ultimo che ha suonato)
  void audio_listen(bool on, uint16_t id = 0);
  void audio_talk(bool on, uint16_t id = 0);
  bool audio_listening() const { return this->listen_id_ != 0; }
  bool audio_talking() const { return this->talk_id_ != 0; }
  bool audio_active() const { return this->listen_id_ || this->talk_id_; }
  void audio_stop() { this->audio_talk(false); this->audio_listen(false); }

  void add_on_change_callback(std::function<void()> &&cb) { this->change_cb_.add(std::move(cb)); }
  // campanello: (indirizzo della foto, "" se la telecamera non è raggiungibile; nome del dispositivo)
  void add_on_ring_callback(std::function<void(std::string, std::string)> &&cb) { this->ring_cb_.add(std::move(cb)); }
  // ha risposto un'altra postazione: (nome del campanello, chi ha risposto, "" se non si sa)
  void add_on_ring_end_callback(std::function<void(std::string, std::string)> &&cb) { this->ring_end_cb_.add(std::move(cb)); }

 protected:
  enum WsState : uint8_t { WS_IDLE, WS_RESOLVING, WS_CONNECTING, WS_HANDSHAKE, WS_OPEN };

  // WebSocket
  void ws_connect_();                 // risolve il nome (mDNS se .local) e poi apre il socket
  void ws_open_socket_(uint32_t ip);  // ip in ordine di rete
  void ws_close_(const char *why, uint32_t retry_ms = 5000);
  void ws_poll_();
  bool ws_send_frame_(uint8_t opcode, const char *data, size_t len);
  bool send_json_(const std::string &s);
  void parse_frames_();

  // protocollo
  void on_message_(const std::string &text);
  void rebuild_lists_();
  void changed_() { this->dirty_ = true; }

  // relè del pannello
  void dev_hello_();
  void dev_state_();
  void dev_command_(uint16_t tag, uint8_t code, uint8_t ch, uint8_t val);
  void apply_power_on_();

  // audio
  void audio_frame_(const std::string &payload);  // frame binario dall'ESP rete
  void audio_poll_();                             // microfono -> ESP rete; altoparlante acceso/spento
  void audio_reset_();                            // collegamento caduto

  std::string host_, pin_;
  uint16_t port_ = 80;
  switch_::Switch *relay_ = nullptr;

  int sock_ = -1;
  void *search_ = nullptr;  // ricerca mDNS in corso (mdns_search_once_t)
  WsState ws_ = WS_IDLE;
  uint32_t next_try_ = 0, state_since_ = 0, last_rx_ = 0, last_ping_ = 0, last_hb_ = 0;
  std::string rx_;    // byte ricevuti non ancora interpretati
  std::string frag_;  // messaggio a pezzi (continuation frame)
  bool authed_ = false;

  std::vector<EnhNode> nodes_;
  std::vector<EnhCand> cands_;
  bool pair_open_ = false;
  uint32_t pair_until_ = 0;
  std::string toggle_names_, toggle_ids_, sensor_names_, sensor_ids_, camera_names_, camera_ids_;
  std::string last_msg_;
  bool last_msg_error_ = false;
  uint32_t msg_count_ = 0;
  bool dirty_ = false;
  CallbackManager<void()> change_cb_;
  CallbackManager<void(std::string, std::string)> ring_cb_;
  CallbackManager<void(std::string, std::string)> ring_end_cb_;

  char mac_[18] = {0};
  uint16_t dev_id_ = 0;          // id del relè del pannello nel registro (0 = non abbinato)
  uint8_t power_on_ = 2;         // POWER_ON_LAST
  ESPPreferenceObject pref_;
  bool relay_applied_ = false;

  uint16_t ring_id_ = 0, listen_id_ = 0, talk_id_ = 0;
  bool spk_on_ = false, mic_on_ = false;
  uint32_t mic_off_at_ = 0;
  std::string *spk_pre_ = nullptr;  // riserva iniziale dell'altoparlante
#ifdef USE_ESPNOW_HOME_MIC
  microphone::MicrophoneSource *mic_ = nullptr;
  StreamBufferHandle_t mic_buf_ = nullptr;  // dal task del microfono al loop()
#endif
#ifdef USE_ESPNOW_HOME_SPEAKER
  speaker::Speaker *spk_ = nullptr;
#endif
};

class ChangeTrigger : public Trigger<> {
 public:
  explicit ChangeTrigger(EspNowHome *parent) {
    parent->add_on_change_callback([this]() { this->trigger(); });
  }
};

class RingTrigger : public Trigger<std::string, std::string> {
 public:
  explicit RingTrigger(EspNowHome *parent) {
    parent->add_on_ring_callback([this](std::string url, std::string name) { this->trigger(url, name); });
  }
};

class RingEndTrigger : public Trigger<std::string, std::string> {
 public:
  explicit RingEndTrigger(EspNowHome *parent) {
    parent->add_on_ring_end_callback([this](std::string name, std::string by) { this->trigger(name, by); });
  }
};

}  // namespace esphome::espnow_home
