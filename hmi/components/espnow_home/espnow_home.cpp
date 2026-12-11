#include "espnow_home.h"

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/network/util.h"
#include "esphome/components/wifi/wifi_component.h"

#include <ArduinoJson.h>
#include <cmath>
#include <esp_random.h>
#include <fcntl.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#ifdef USE_MDNS
#include <mdns.h>
#endif

#include <algorithm>
#include <cerrno>
#include <cstring>

namespace esphome::espnow_home {

static const char *const TAG = "espnow_home";

// Stessi valori di lib/protocol/protocol.h di ESP-NOW Home
enum : uint8_t { NODE_RELAY = 1, NODE_TEMP_HUM = 2, NODE_PIR = 3, NODE_CONTACT = 4, NODE_CAMERA = 5, NODE_SENSORS = 6, NODE_MOTOR = 7, NODE_THERMO = 8 };

// Misure del nodo "sensori": chiave, nome nello slot, formato
struct MeasInfo { const char *key, *label, *fmt; };
static const MeasInfo MEAS[] = {
    {"temp", " temperatura", "%.1f \xC2\xB0" "C"}, {"hum", " umidit\xC3\xA0", "%.0f %%"},
    {"temp2", " sonda", "%.1f \xC2\xB0" "C"},      {"press", " pressione", "%.0f hPa"},
    {"lux", " luce", "%.0f lux"},                {"co2", " CO2", "%.0f ppm"},
    {"sound", " rumore", "%.0f/100"},            {"gas", " aria", "%.0f k\xCE\xA9"},
};
enum : uint8_t { CMD_SET = 1, CMD_TOGGLE = 2, CMD_GET = 3, CMD_POWER_ON = 4, CMD_UNPAIR = 5 };
enum : uint8_t { ACK_OK = 0, ACK_ERR_CMD = 1, ACK_ERR_ARG = 2 };
enum : uint8_t { POWER_ON_OFF = 0, POWER_ON_ON = 1, POWER_ON_LAST = 2 };

static const uint32_t RETRY_MS = 5000;
static const uint32_t AUTH_FAIL_RETRY_MS = 65000;  // PIN sbagliato: si aspetta oltre il blocco di 1 min dell'ESP rete
static const uint32_t CONNECT_TIMEOUT_MS = 5000;
static const uint32_t MDNS_TIMEOUT_MS = 3000;
static const uint32_t PING_MS = 30000;
static const uint32_t RX_TIMEOUT_MS = 75000;       // niente dall'ESP rete (neanche il pong): si ricollega
static const uint32_t HEARTBEAT_MS = 60000;
static const size_t MAX_MESSAGE = 65536;  // snapshot con 60 dispositivi

// Audio del citofono (stesso formato della pagina e di src/rete/web.cpp)
static const uint32_t AUDIO_FS = 16000;           // campioni al secondo, 16 bit mono
static const size_t AUDIO_FRAME = 320;             // campioni per frame verso il citofono (20 ms)
static const size_t AUDIO_PREBUF = AUDIO_FS / 10 * 2;  // 100 ms di riserva prima di far partire l'altoparlante
static const float AUDIO_GAIN = 4.0f;              // il microfono del citofono è basso (come la pagina)
static const float AUDIO_PEAK = 30000.0f;          // limitatore: oltre si abbassa il guadagno invece di saturare
static const char *const PREFIX = "ESP \xC2\xB7 ";  // "ESP · " davanti ai nomi negli elenchi degli slot

static std::string b64(const uint8_t *in, size_t len) {
  static const char *const T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (size_t i = 0; i < len; i += 3) {
    uint32_t v = in[i] << 16 | (i + 1 < len ? in[i + 1] << 8 : 0) | (i + 2 < len ? in[i + 2] : 0);
    out += T[(v >> 18) & 63];
    out += T[(v >> 12) & 63];
    out += i + 1 < len ? T[(v >> 6) & 63] : '=';
    out += i + 2 < len ? T[v & 63] : '=';
  }
  return out;
}

// ============================================================
// Avvio
// ============================================================
void EspNowHome::setup() {
  uint8_t mac[6];
  get_mac_address_raw(mac);
  snprintf(this->mac_, sizeof(this->mac_), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4],
           mac[5]);
  if (this->relay_ != nullptr) {
    this->pref_ = global_preferences->make_preference<uint8_t>(fnv1_hash("espnow_home_power_on"));
    uint8_t v;
    if (this->pref_.load(&v) && v <= POWER_ON_LAST) this->power_on_ = v;
    this->apply_power_on_();
    this->relay_->add_on_state_callback([this](bool) { this->dev_state_(); });
  }
#ifdef USE_ESPNOW_HOME_MIC
  if (this->mic_ != nullptr) {
    // il microfono chiama dal suo task: i campioni passano al loop() da qui (0,5 s, quello che non ci sta si perde)
    this->mic_buf_ = xStreamBufferCreate(AUDIO_FS, 1);
    this->mic_->add_data_callback([this](const microphone::AudioCapture &c) {
      if (this->mic_buf_ != nullptr) xStreamBufferSend(this->mic_buf_, c.data.data(), c.data.size(), 0);
    });
  }
#endif
}

void EspNowHome::dump_config() {
  ESP_LOGCONFIG(TAG, "ESP-NOW Home: ws://%s:%u/ws", this->host_.c_str(), this->port_);
  if (this->relay_ != nullptr)
    ESP_LOGCONFIG(TAG, "  Rele' del pannello: %s, dopo un blackout: %s", this->mac_,
                  this->power_on_ == POWER_ON_ON ? "acceso" : this->power_on_ == POWER_ON_OFF ? "spento" : "com'era");
  if (this->has_speaker() || this->has_microphone())
    ESP_LOGCONFIG(TAG, "  Audio del citofono: altoparlante %s, microfono %s", this->has_speaker() ? "si'" : "no",
                  this->has_microphone() ? "si'" : "no");
}

void EspNowHome::loop() {
  this->ws_poll_();
  this->audio_poll_();
  if (this->dirty_) {
    this->dirty_ = false;
    this->change_cb_.call();
  }
}

// ============================================================
// WebSocket (socket TCP non bloccante, client RFC 6455 minimo)
// ============================================================
static bool ends_with(const std::string &s, const char *suffix) {
  size_t n = strlen(suffix);
  return s.size() > n && s.compare(s.size() - n, n, suffix) == 0;
}

// Nome .local: ricerca mDNS asincrona (non blocca lo schermo), a ogni ricollegamento, così se l'ESP rete
// cambia IP si ritrova da sola. Altrimenti IP scritto a mano o nome DNS normale.
void EspNowHome::ws_connect_() {
  if (ends_with(this->host_, ".local")) {
#ifdef USE_MDNS
    std::string name = this->host_.substr(0, this->host_.size() - 6);
    this->search_ = mdns_query_async_new(name.c_str(), nullptr, nullptr, MDNS_TYPE_A, MDNS_TIMEOUT_MS, 1, nullptr);
    if (this->search_ == nullptr) {
      this->next_try_ = millis() + RETRY_MS;
      return;
    }
    this->ws_ = WS_RESOLVING;
    this->state_since_ = millis();
#else
    ESP_LOGE(TAG, "Per un nome .local serve mdns attivo: usa un IP");
    this->next_try_ = millis() + 60000;
#endif
    return;
  }
  char port[6];
  snprintf(port, sizeof(port), "%u", this->port_);
  struct addrinfo hints = {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = nullptr;
  if (getaddrinfo(this->host_.c_str(), port, &hints, &res) != 0 || res == nullptr) {
    ESP_LOGW(TAG, "Indirizzo dell'ESP rete \"%s\" non trovato", this->host_.c_str());
    this->next_try_ = millis() + 2 * RETRY_MS;
    return;
  }
  uint32_t ip = ((struct sockaddr_in *) res->ai_addr)->sin_addr.s_addr;
  freeaddrinfo(res);
  this->ws_open_socket_(ip);
}

void EspNowHome::ws_open_socket_(uint32_t ip) {
  this->sock_ = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (this->sock_ < 0) {
    this->next_try_ = millis() + RETRY_MS;
    return;
  }
  ::fcntl(this->sock_, F_SETFL, ::fcntl(this->sock_, F_GETFL, 0) | O_NONBLOCK);
  int one = 1;
  ::setsockopt(this->sock_, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  struct sockaddr_in addr = {};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(this->port_);
  addr.sin_addr.s_addr = ip;
  int r = ::connect(this->sock_, (struct sockaddr *) &addr, sizeof(addr));
  if (r < 0 && errno != EINPROGRESS) {
    this->ws_close_("collegamento rifiutato");
    return;
  }
  this->ws_ = WS_CONNECTING;
  this->state_since_ = millis();
}

void EspNowHome::ws_close_(const char *why, uint32_t retry_ms) {
#ifdef USE_MDNS
  if (this->search_ != nullptr) {
    mdns_query_async_delete((mdns_search_once_t *) this->search_);
    this->search_ = nullptr;
  }
#endif
  if (this->sock_ >= 0) {
    ::close(this->sock_);
    this->sock_ = -1;
  }
  bool was = this->authed_;
  if (this->ws_ != WS_IDLE) ESP_LOGW(TAG, "Scollegato dall'ESP rete: %s", why);
  this->ws_ = WS_IDLE;
  this->authed_ = false;
  this->rx_.clear();
  this->frag_.clear();
  this->audio_reset_();
  this->next_try_ = millis() + retry_ms;
  if (was) {
    this->pair_open_ = false;
    this->cands_.clear();
    this->changed_();  // gli slot mostrano "non disponibile"
  }
}

// Manda un frame WebSocket (RFC 6455): intestazione, lunghezza a 7 o 16 bit, maschera casuale obbligatoria per un
// client. Il socket è non bloccante: se il buffer TCP è pieno riprova per 300 ms al massimo, poi chiude il collegamento.
bool EspNowHome::ws_send_frame_(uint8_t opcode, const char *data, size_t len) {
  if (this->sock_ < 0 || len >= 65536) return false;
  std::string f;
  f.reserve(len + 8);
  f += (char) (0x80 | opcode);
  if (len < 126) {
    f += (char) (0x80 | len);
  } else {
    f += (char) (0x80 | 126);
    f += (char) (len >> 8);
    f += (char) (len & 0xFF);
  }
  uint8_t mask[4];
  esp_fill_random(mask, sizeof(mask));
  f.append((const char *) mask, 4);
  for (size_t i = 0; i < len; i++) f += (char) (data[i] ^ mask[i & 3]);

  size_t off = 0;
  uint32_t t0 = millis();
  while (off < f.size()) {
    int n = ::send(this->sock_, f.data() + off, f.size() - off, 0);
    if (n > 0) {
      off += n;
    } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && millis() - t0 < 300) {
      delay(1);
    } else {
      this->ws_close_("invio non riuscito");
      return false;
    }
  }
  return true;
}

bool EspNowHome::send_json_(const std::string &s) {
  if (this->ws_ != WS_OPEN) return false;
  return this->ws_send_frame_(0x1, s.data(), s.size());
}

void EspNowHome::ws_poll_() {
  uint32_t now = millis();
  if (!network::is_connected()) {
    if (this->ws_ != WS_IDLE) this->ws_close_("WiFi non collegato");
    return;
  }

  switch (this->ws_) {
    case WS_IDLE:
      if ((int32_t) (now - this->next_try_) >= 0) this->ws_connect_();
      return;

    case WS_RESOLVING: {
#ifdef USE_MDNS
      mdns_result_t *res = nullptr;
      uint8_t num = 0;
      if (!mdns_query_async_get_results((mdns_search_once_t *) this->search_, 0, &res, &num)) {
        if (now - this->state_since_ > MDNS_TIMEOUT_MS + 2000) this->ws_close_("ricerca mDNS bloccata");
        return;  // ancora in corso
      }
      uint32_t ip = 0;
      for (mdns_result_t *r = res; r != nullptr && !ip; r = r->next)
        for (mdns_ip_addr_t *a = r->addr; a != nullptr && !ip; a = a->next)
          if (a->addr.type == ESP_IPADDR_TYPE_V4) ip = a->addr.u_addr.ip4.addr;
      if (res != nullptr) mdns_query_results_free(res);
      mdns_query_async_delete((mdns_search_once_t *) this->search_);
      this->search_ = nullptr;
      if (!ip) {
        ESP_LOGW(TAG, "%s non trovato in rete (mDNS): ESP rete accesa?", this->host_.c_str());
        this->ws_ = WS_IDLE;
        this->next_try_ = now + RETRY_MS;
        return;
      }
      ESP_LOGD(TAG, "%s = %s", this->host_.c_str(), inet_ntoa(*(struct in_addr *) &ip));
      this->ws_ = WS_IDLE;
      this->ws_open_socket_(ip);
#endif
      return;
    }

    case WS_CONNECTING: {
      fd_set wr;
      FD_ZERO(&wr);
      FD_SET(this->sock_, &wr);
      struct timeval tv = {0, 0};
      if (::select(this->sock_ + 1, nullptr, &wr, nullptr, &tv) > 0) {
        int err = 0;
        socklen_t l = sizeof(err);
        ::getsockopt(this->sock_, SOL_SOCKET, SO_ERROR, &err, &l);
        if (err) {
          this->ws_close_("ESP rete non raggiungibile");
          return;
        }
        uint8_t key[16];
        esp_fill_random(key, sizeof(key));
        std::string req = "GET /ws HTTP/1.1\r\nHost: " + this->host_ +
                          "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + b64(key, 16) +
                          "\r\nSec-WebSocket-Version: 13\r\n\r\n";
        if (::send(this->sock_, req.data(), req.size(), 0) != (int) req.size()) {
          this->ws_close_("richiesta non inviata");
          return;
        }
        this->ws_ = WS_HANDSHAKE;
        this->state_since_ = now;
        this->rx_.clear();
      } else if (now - this->state_since_ > CONNECT_TIMEOUT_MS) {
        this->ws_close_("ESP rete non raggiungibile");
      }
      return;
    }

    case WS_HANDSHAKE:
    case WS_OPEN:
      break;
  }

  // lettura di quello che è arrivato (al massimo 16 KB per giro, per non bloccare LVGL)
  char buf[1024];
  for (int k = 0; k < 16; k++) {
    int n = ::recv(this->sock_, buf, sizeof(buf), MSG_DONTWAIT);
    if (n > 0) {
      this->rx_.append(buf, n);
      this->last_rx_ = now;
      continue;
    }
    if (n == 0) {
      this->ws_close_("chiuso dall'ESP rete");
      return;
    }
    if (errno != EAGAIN && errno != EWOULDBLOCK) {
      this->ws_close_("errore di ricezione");
      return;
    }
    break;
  }

  if (this->ws_ == WS_HANDSHAKE) {
    size_t end = this->rx_.find("\r\n\r\n");
    if (end == std::string::npos) {
      if (now - this->state_since_ > CONNECT_TIMEOUT_MS) this->ws_close_("nessuna risposta");
      return;
    }
    if (this->rx_.compare(0, 12, "HTTP/1.1 101") != 0) {
      this->ws_close_("WebSocket rifiutato");
      return;
    }
    this->rx_.erase(0, end + 4);
    this->ws_ = WS_OPEN;
    this->last_rx_ = this->last_ping_ = now;
    JsonDocument d;
    d["cmd"] = "auth";
    d["pin"] = this->pin_;
    d["session"] = false;
    std::string s;
    serializeJson(d, s);
    this->send_json_(s);
  }

  this->parse_frames_();
  if (this->ws_ != WS_OPEN) return;

  if (now - this->last_ping_ > PING_MS) {
    this->last_ping_ = now;
    this->ws_send_frame_(0x9, "", 0);
  }
  if (now - this->last_rx_ > RX_TIMEOUT_MS) {
    this->ws_close_("l'ESP rete non risponde");
    return;
  }
  if (this->relay_ != nullptr && this->dev_id_ && now - this->last_hb_ > HEARTBEAT_MS) {
    this->last_hb_ = now;
    JsonDocument d;
    d["cmd"] = "dev_hb";
    d["rssi"] = wifi::global_wifi_component != nullptr ? wifi::global_wifi_component->wifi_rssi() : 0;
    std::string s;
    serializeJson(d, s);
    this->send_json_(s);
  }
}

void EspNowHome::parse_frames_() {
  while (this->sock_ >= 0 && this->rx_.size() >= 2) {
    const uint8_t *p = (const uint8_t *) this->rx_.data();
    bool fin = p[0] & 0x80;
    uint8_t op = p[0] & 0x0F;
    bool masked = p[1] & 0x80;
    uint64_t len = p[1] & 0x7F;
    size_t h = 2;
    if (len == 126) {
      if (this->rx_.size() < 4) return;
      len = (p[2] << 8) | p[3];
      h = 4;
    } else if (len == 127) {
      if (this->rx_.size() < 10) return;
      len = 0;
      for (int k = 0; k < 8; k++) len = (len << 8) | p[2 + k];
      h = 10;
    }
    if (len > MAX_MESSAGE) {
      this->ws_close_("messaggio troppo lungo");
      return;
    }
    size_t mh = masked ? h + 4 : h;
    if (this->rx_.size() < mh + len) return;  // frame non ancora completo
    std::string payload = this->rx_.substr(mh, len);
    if (masked)
      for (size_t i = 0; i < len; i++) payload[i] ^= p[h + (i & 3)];
    this->rx_.erase(0, mh + len);

    switch (op) {
      case 0x1:  // testo
        if (fin) this->on_message_(payload);
        else this->frag_ = payload;
        break;
      case 0x0:  // seguito di un messaggio a pezzi
        this->frag_ += payload;
        if (fin) {
          std::string m;
          m.swap(this->frag_);
          this->on_message_(m);
        }
        break;
      case 0x8:
        this->ws_close_("chiuso dall'ESP rete");
        return;
      case 0x9:  // ping -> pong
        this->ws_send_frame_(0xA, payload.data(), payload.size());
        break;
      case 0x2:  // binario: audio del citofono
        if (fin) this->audio_frame_(payload);
        break;
      default:  // pong: niente
        break;
    }
  }
}

// ============================================================
// Audio del citofono (opzionale: microfono e altoparlante in pages/espnow_home_audio.yaml)
// ============================================================
bool EspNowHome::has_speaker() const {
#ifdef USE_ESPNOW_HOME_SPEAKER
  return this->spk_ != nullptr;
#else
  return false;
#endif
}

bool EspNowHome::has_microphone() const {
#ifdef USE_ESPNOW_HOME_MIC
  return this->mic_ != nullptr;
#else
  return false;
#endif
}

static std::string audio_cmd_json(const char *cmd, uint16_t id, bool on) {
  JsonDocument d;
  d["cmd"] = cmd;
  d["id"] = id;
  d["on"] = on;
  std::string s;
  serializeJson(d, s);
  return s;
}

void EspNowHome::ring_ack(uint16_t id) {
  if (id == 0) id = this->ring_id_;
  if (id == 0 || !this->authed_) return;
  JsonDocument d;
  d["cmd"] = "ring_ack";
  d["id"] = id;
  d["da"] = App.get_friendly_name().empty() ? App.get_name() : App.get_friendly_name();
  std::string s;
  serializeJson(d, s);
  this->send_json_(s);
}

void EspNowHome::audio_listen(bool on, uint16_t id) {
  if (on) {
    if (id == 0) id = this->ring_id_;
    if (id == 0 || !this->has_speaker() || !this->authed_) {
      ESP_LOGW(TAG, "Ascolto: %s", id == 0 ? "nessun citofono ha ancora suonato"
                                   : !this->has_speaker() ? "nessun altoparlante configurato" : "non collegato");
      return;
    }
    if (this->listen_id_ == id) return;
    if (this->listen_id_) this->send_json_(audio_cmd_json("listen", this->listen_id_, false));
    this->listen_id_ = id;
    this->send_json_(audio_cmd_json("listen", id, true));
    ESP_LOGI(TAG, "In ascolto del citofono %u", id);
  } else if (this->listen_id_) {
    this->send_json_(audio_cmd_json("listen", this->listen_id_, false));
    this->listen_id_ = 0;
    ESP_LOGI(TAG, "Ascolto finito");
  }
}

void EspNowHome::audio_talk(bool on, uint16_t id) {
  if (on) {
    if (id == 0) id = this->listen_id_ ? this->listen_id_ : this->ring_id_;
    if (id == 0 || !this->has_microphone() || !this->authed_) {
      ESP_LOGW(TAG, "Parla: %s", id == 0 ? "nessun citofono ha ancora suonato"
                                 : !this->has_microphone() ? "nessun microfono configurato" : "non collegato");
      return;
    }
    if (this->talk_id_ == id) return;
    if (this->talk_id_) this->send_json_(audio_cmd_json("talk", this->talk_id_, false));
    this->talk_id_ = id;
    this->send_json_(audio_cmd_json("talk", id, true));
    ESP_LOGI(TAG, "Parlo al citofono %u", id);
  } else if (this->talk_id_) {
    this->send_json_(audio_cmd_json("talk", this->talk_id_, false));
    this->talk_id_ = 0;
    ESP_LOGI(TAG, "Fine del parlato");
  }
}

void EspNowHome::audio_reset_() {
  this->listen_id_ = this->talk_id_ = 0;  // l'ESP rete li dimentica da sé quando il collegamento cade
}

// [2, id basso, id alto, PCM]: microfono del citofono
void EspNowHome::audio_frame_(const std::string &payload) {
#ifdef USE_ESPNOW_HOME_SPEAKER
  if (payload.size() < 5 || payload.size() > 3 + 4096 || (uint8_t) payload[0] != 2) return;
  uint16_t id = (uint8_t) payload[1] | ((uint8_t) payload[2] << 8);
  if (!this->spk_on_ || id != this->listen_id_) return;
  size_t n = (payload.size() - 3) / 2;
  int16_t pcm[n];
  memcpy(pcm, payload.data() + 3, n * 2);
  // guadagno con limitatore: il picco del frame decide quanto si può alzare, il guadagno risale piano
  int peak = 1;
  for (size_t i = 0; i < n; i++) peak = std::max(peak, abs((int) pcm[i]));
  static float g = AUDIO_GAIN;
  float lim = AUDIO_PEAK / peak;
  g = std::min(lim, std::min(AUDIO_GAIN, g * 1.05f));
  for (size_t i = 0; i < n; i++) pcm[i] = (int16_t) lroundf(pcm[i] * g);
  if (this->spk_pre_ != nullptr) {
    // riserva iniziale: senza, il primo ritardo della rete svuota subito l'altoparlante (scricchiolii)
    this->spk_pre_->append((const char *) pcm, n * 2);
    if (this->spk_pre_->size() < AUDIO_PREBUF) return;
    this->spk_->play((const uint8_t *) this->spk_pre_->data(), this->spk_pre_->size(), 0);
    delete this->spk_pre_;
    this->spk_pre_ = nullptr;
    return;
  }
  this->spk_->play((const uint8_t *) pcm, n * 2, 0);  // buffer pieno: il frame si perde
#endif
}

// Altoparlante e microfono condividono il bus I2S (BCLK e LRCLK), quindi uno alla volta:
// mentre si parla l'altoparlante è spento (il pannello non cancella l'eco), poi riparte.
void EspNowHome::audio_poll_() {
#ifdef USE_ESPNOW_HOME_SPEAKER
  if (this->spk_ != nullptr) {
    bool want = this->listen_id_ && !this->talk_id_;
    // dopo il microfono si aspetta che liberi il bus (si ferma nel suo task)
    bool bus_free = !this->mic_on_ && millis() - this->mic_off_at_ > 300;
    if (want && !this->spk_on_ && bus_free) {
      this->spk_->set_audio_stream_info(audio::AudioStreamInfo(16, 1, AUDIO_FS));
      this->spk_->start();
      this->spk_on_ = true;
      delete this->spk_pre_;
      this->spk_pre_ = new std::string();
      this->spk_pre_->reserve(AUDIO_PREBUF + 1024);
    } else if (!want && this->spk_on_) {
      this->spk_->stop();
      this->spk_on_ = false;
      delete this->spk_pre_;
      this->spk_pre_ = nullptr;
    }
  }
  bool spk_free = this->spk_ == nullptr || this->spk_->is_stopped();
#else
  bool spk_free = true;
#endif
#ifdef USE_ESPNOW_HOME_MIC
  if (this->mic_ != nullptr) {
    bool want = this->talk_id_ != 0;
    if (want && !this->mic_on_ && spk_free) {
      xStreamBufferReset(this->mic_buf_);
      this->mic_->start();
      this->mic_on_ = true;
    } else if (!want && this->mic_on_) {
      this->mic_->stop();
      this->mic_on_ = false;
      this->mic_off_at_ = millis();
    }
    // [1, id basso, id alto, 320 campioni]: al massimo 8 frame per giro, il resto al giro dopo
    uint8_t f[3 + AUDIO_FRAME * 2];
    for (int k = 0; k < 8 && xStreamBufferBytesAvailable(this->mic_buf_) >= AUDIO_FRAME * 2; k++) {
      xStreamBufferReceive(this->mic_buf_, f + 3, AUDIO_FRAME * 2, 0);
      if (!this->talk_id_ || this->ws_ != WS_OPEN) continue;  // coda dopo "smetti di parlare": si butta
      f[0] = 1;
      f[1] = this->talk_id_ & 0xFF;
      f[2] = this->talk_id_ >> 8;
      if (!this->ws_send_frame_(0x2, (const char *) f, sizeof(f))) break;
    }
  }
#endif
  (void) spk_free;
}

// ============================================================
// Protocollo
// ============================================================
static void parse_node(JsonObjectConst o, EnhNode &n) {
  n.id = o["id"] | 0;
  n.name = o["name"] | "";
  n.room = o["room"] | "";
  n.type = o["typeId"] | 0;
  n.channels = o["channels"] | 1;
  n.online = strcmp(o["status"] | "", "online") == 0;
  n.battery = o["battery"] | false;
  n.wifi = o["wifi"] | false;
  JsonArrayConst on = o["on"];
  n.has_relay = !on.isNull();
  n.mask = 0;
  int ch = 0;
  for (JsonVariantConst v : on) {
    if (v.as<bool>()) n.mask |= 1 << ch;
    ch++;
  }
  n.has_th = o["temp"].is<float>();
  n.temp = o["temp"] | 0.0f;
  n.hum = o["hum"] | 0.0f;
  if (n.type == NODE_MOTOR && o["pos"].is<int>()) {   // motore: interruttore "aperto (non chiuso) / chiuso"
    n.pos = o["pos"].as<int>();
    n.moving = o["moving"] | 0;
    n.has_relay = true;
    n.channels = 1;
    n.mask = (n.pos > 0 || n.moving == 1) ? 1 : 0;
  }
  JsonObjectConst th = o["thermo"];
  n.has_thermo = n.type == NODE_THERMO && th["mode"].is<const char *>();
  if (n.has_thermo) {   // termostato: interruttore "automatico (o sempre acceso) / spento"
    n.has_relay = true;
    n.channels = 1;
    n.mask = strcmp(th["mode"] | "off", "off") ? 1 : 0;
    n.thermo_relay = th["on"] | false;
    n.thermo_cool = th["cool"] | false;
    n.thermo_set = th["set"] | NAN;
    n.thermo_temp = th["srcTemp"] | NAN;
  }
  n.meas.clear();
  for (JsonPairConst kv : o["meas"].as<JsonObjectConst>()) n.meas.emplace_back(kv.key().c_str(), kv.value().as<float>());
  for (JsonVariantConst k : o["kinds"].as<JsonArrayConst>()) n.meas.emplace_back(std::string(k | ""), NAN);
  n.has_bin = o["active"].is<bool>();
  n.active = o["active"] | false;
  n.batt = o["batt"] | 0;
  n.ip = o["ip"] | "";
  n.cam_key = o["camKey"] | "";
}

void EspNowHome::on_message_(const std::string &text) {
  JsonDocument d;
  if (deserializeJson(d, text)) return;
  const char *evt = d["evt"] | "";
  if (!strcmp(evt, "hb")) return;  // battito dell'ESP rete (ogni 5 s): niente da aggiornare

  if (!strcmp(evt, "auth")) {
    if (d["ok"] | false) {
      this->authed_ = true;
      ESP_LOGI(TAG, "Collegato all'ESP rete %s", this->host_.c_str());
    } else {
      this->last_msg_ = d["err"] | "Accesso rifiutato: controlla il PIN";
      this->last_msg_error_ = true;
      this->msg_count_++;
      ESP_LOGW(TAG, "%s", this->last_msg_.c_str());
      this->ws_close_("accesso rifiutato", AUTH_FAIL_RETRY_MS);
    }
    this->changed_();
    return;
  }

  bool pair_changed = false;
  if (!strcmp(evt, "snapshot")) {
    this->nodes_.clear();
    for (JsonObjectConst o : d["nodes"].as<JsonArrayConst>()) {
      EnhNode n;
      parse_node(o, n);
      this->nodes_.push_back(n);
    }
    pair_changed = true;
    this->rebuild_lists_();
    this->dev_hello_();
  } else if (!strcmp(evt, "node")) {
    EnhNode n;
    parse_node(d["node"].as<JsonObjectConst>(), n);
    auto it = std::find_if(this->nodes_.begin(), this->nodes_.end(), [&](const EnhNode &x) { return x.id == n.id; });
    if (it != this->nodes_.end()) *it = n;
    else this->nodes_.push_back(n);
    this->rebuild_lists_();
  } else if (!strcmp(evt, "removed")) {
    uint16_t id = d["id"] | 0;
    this->nodes_.erase(std::remove_if(this->nodes_.begin(), this->nodes_.end(),
                                      [id](const EnhNode &x) { return x.id == id; }),
                       this->nodes_.end());
    this->rebuild_lists_();
  } else if (!strcmp(evt, "pair")) {
    pair_changed = true;
  } else if (!strcmp(evt, "msg")) {
    this->last_msg_ = d["text"] | "";
    this->last_msg_error_ = d["error"] | false;
    this->msg_count_++;
  } else if (!strcmp(evt, "dev_status")) {
    this->dev_id_ = (d["paired"] | false) ? (uint16_t) (d["id"] | 0) : 0;
    ESP_LOGI(TAG, "Rele' del pannello: %s", this->dev_id_ ? "abbinato" : "non abbinato");
    this->dev_state_();
    this->last_hb_ = millis();
  } else if (!strcmp(evt, "ring")) {
    uint16_t id = d["id"] | 0;
    const EnhNode *n = this->node(id);
    std::string name = n != nullptr ? n->name : std::string(d["name"] | "");
    std::string url = this->camera_url("enh:" + std::to_string(id) + "/c");
    this->ring_id_ = id;
    ESP_LOGI(TAG, "Suonano al citofono \"%s\"", name.c_str());
    this->ring_cb_.call(url, name);
    return;
  } else if (!strcmp(evt, "ring_end")) {   // ha risposto un'altra postazione
    uint16_t id = d["id"] | 0;
    if (id != this->ring_id_ || this->audio_active()) return;   // qui la chiamata è già presa
    const EnhNode *n = this->node(id);
    std::string name = n != nullptr ? n->name : std::string(d["name"] | "");
    std::string by = d["da"] | "";
    this->ring_id_ = 0;
    ESP_LOGI(TAG, "Citofono \"%s\": ha risposto %s", name.c_str(), by.empty() ? "un'altra postazione" : by.c_str());
    this->ring_end_cb_.call(name, by);
    return;
  } else if (!strcmp(evt, "dev_cmd")) {
    this->dev_command_(d["tag"] | 0, d["code"] | 0, d["ch"] | 0, d["val"] | 0);
    return;
  } else {
    return;  // wifi, ota, ...: non servono all'HMI
  }

  if (pair_changed) {
    JsonObjectConst p = d["pair"];
    bool was_open = this->pair_open_;
    this->pair_open_ = p["open"] | false;
    this->pair_until_ = millis() + (uint32_t) (p["left"] | 0) * 1000;
    this->cands_.clear();
    for (JsonObjectConst c : p["found"].as<JsonArrayConst>()) {
      EnhCand k;
      k.n = c["n"] | 0;
      k.mac = c["mac"] | "";
      k.type = c["type"] | "";
      k.known = c["known"] | "";
      k.channels = c["channels"] | 1;
      k.rssi = c["rssi"] | 0;
      this->cands_.push_back(k);
    }
    // abbinamento appena aperto: il relè del pannello si fa trovare
    if (this->pair_open_ && !was_open && !this->dev_id_) this->dev_hello_();
  }
  this->changed_();
}

const EnhNode *EspNowHome::node(uint16_t id) const {
  for (const auto &n : this->nodes_)
    if (n.id == id) return &n;
  return nullptr;
}

const EnhNode *EspNowHome::node_by_name(const std::string &name) const {
  for (const auto &n : this->nodes_)
    if (n.name == name) return &n;
  return nullptr;
}

// ============================================================
// Slot
// ============================================================
void EspNowHome::rebuild_lists_() {
  std::vector<const EnhNode *> sorted;
  for (const auto &n : this->nodes_) sorted.push_back(&n);
  std::sort(sorted.begin(), sorted.end(), [](const EnhNode *a, const EnhNode *b) { return a->name < b->name; });

  std::string tn, ti, sn, si, cn, ci;
  auto add = [](std::string &names, std::string &ids, const std::string &name, const std::string &id) {
    if (!names.empty()) {
      names += '\n';
      ids += '\n';
    }
    names += name;
    ids += id;
  };
  for (const EnhNode *n : sorted) {
    std::string base = "enh:" + std::to_string(n->id) + "/";
    std::string name = PREFIX + n->name;
    if (n->type == NODE_MOTOR) {
      add(tn, ti, name, base + "0");
      add(sn, si, name + " posizione", base + "pos");
    } else if (n->type == NODE_THERMO) {
      add(tn, ti, name, base + "0");
      add(sn, si, name + " temperatura", base + "t");
    } else if (n->type == NODE_RELAY) {
      for (int ch = 0; ch < n->channels; ch++)
        add(tn, ti, n->channels > 1 ? name + " " + std::to_string(ch + 1) : name, base + std::to_string(ch));
    } else if (n->type == NODE_TEMP_HUM) {
      add(sn, si, name + " temperatura", base + "t");
      add(sn, si, name + " umidit\xC3\xA0", base + "h");
    } else if (n->type == NODE_SENSORS) {
      for (const MeasInfo &mi : MEAS)
        for (const auto &m : n->meas)
          if (m.first == mi.key) add(sn, si, name + mi.label, base + (m.first == "temp" ? "t" : m.first == "hum" ? "h" : m.first));
    } else if (n->type == NODE_PIR || n->type == NODE_CONTACT) {
      add(sn, si, name, base + "b");
    } else if (n->type == NODE_CAMERA) {
      add(cn, ci, name, base + "c");
    }
  }
  this->camera_names_ = cn;
  this->camera_ids_ = ci;
  this->toggle_names_ = tn;
  this->toggle_ids_ = ti;
  this->sensor_names_ = sn;
  this->sensor_ids_ = si;
}

// "enh:7/0" -> nodo 7, parte "0"
static bool split_entity(const std::string &e, uint16_t &id, std::string &part) {
  if (e.compare(0, 4, "enh:") != 0) return false;
  size_t slash = e.find('/', 4);
  if (slash == std::string::npos) return false;
  id = atoi(e.c_str() + 4);
  part = e.substr(slash + 1);
  return id != 0 && !part.empty();
}

std::string EspNowHome::state_of(const std::string &entity) const {
  uint16_t id;
  std::string part;
  if (!split_entity(entity, id, part)) return "unknown";
  const EnhNode *n = this->node(id);
  if (!this->authed_ || n == nullptr || !n->online) return "unavailable";
  char buf[24];
  if (n->type == NODE_MOTOR) {
    // interruttore: "on:apre 35 %" (stato prima dei due punti, testo sotto l'icona dello slot); sensore: "35 %"
    if (n->pos < 0) return "unavailable";
    if (part == "pos") {
      snprintf(buf, sizeof(buf), "%d %%", n->pos);
      return buf;
    }
    snprintf(buf, sizeof(buf), "%s:%s%d %%", n->mask ? "on" : "off",
             n->moving == 1 ? "apre " : n->moving == 2 ? "chiude " : "", n->pos);
    return buf;
  }
  if (n->type == NODE_THERMO) {
    // interruttore: "on:scalda 20.4°" o "on:20.4° > 21°" (testo sotto l'icona); sensore: temperatura
    if (!n->has_thermo) return "unavailable";
    if (part == "t") {
      if (std::isnan(n->thermo_temp)) return "unavailable";
      snprintf(buf, sizeof(buf), "%.1f \xC2\xB0" "C", n->thermo_temp);
      return buf;
    }
    if (std::isnan(n->thermo_temp)) snprintf(buf, sizeof(buf), "%s:soglia %.1f\xC2\xB0", n->mask ? "on" : "off", n->thermo_set);
    else if (n->thermo_relay) snprintf(buf, sizeof(buf), "%s:%s %.1f\xC2\xB0", n->mask ? "on" : "off",
                                       n->thermo_cool ? "raffr." : "scalda", n->thermo_temp);
    else snprintf(buf, sizeof(buf), "%s:%.1f\xC2\xB0 > %.1f\xC2\xB0", n->mask ? "on" : "off", n->thermo_temp, n->thermo_set);
    return buf;
  }
  if (part[0] >= '0' && part[0] <= '9') {
    int ch = atoi(part.c_str());
    if (!n->has_relay || ch >= n->channels) return "unavailable";
    return (n->mask >> ch) & 1 ? "on" : "off";
  }
  if (n->type == NODE_SENSORS) {
    std::string key = part == "t" ? "temp" : part == "h" ? "hum" : part;
    for (const MeasInfo &mi : MEAS)
      if (key == mi.key)
        for (const auto &m : n->meas)
          if (m.first == key && !std::isnan(m.second)) {
            snprintf(buf, sizeof(buf), mi.fmt, m.second);
            return buf;
          }
    return "unavailable";
  }
  if (part == "t" && n->has_th) {
    snprintf(buf, sizeof(buf), "%.1f \xC2\xB0" "C", n->temp);
    return buf;
  }
  if (part == "h" && n->has_th) {
    snprintf(buf, sizeof(buf), "%.0f %%", n->hum);
    return buf;
  }
  if (part == "b" && n->has_bin) {
    if (n->type == NODE_PIR) return n->active ? "Movimento" : "Nessuno";
    return n->active ? "Aperto" : "Chiuso";
  }
  return "unavailable";
}

std::string EspNowHome::camera_url(const std::string &entity) const {
  uint16_t id;
  std::string part;
  if (!split_entity(entity, id, part) || part != "c") return "";
  const EnhNode *n = this->node(id);
  if (n == nullptr || n->ip.empty() || n->cam_key.empty()) return "";
  return "http://" + n->ip + "/foto.jpg?k=" + n->cam_key;
}

bool EspNowHome::toggle(const std::string &entity) {
  uint16_t id;
  std::string part;
  if (!split_entity(entity, id, part) || !this->authed_) return false;
  const EnhNode *n = this->node(id);
  if (n == nullptr || !n->has_relay || part[0] < '0' || part[0] > '9') return false;
  int ch = atoi(part.c_str());
  JsonDocument d;
  if (n->type == NODE_MOTOR || n->type == NODE_THERMO) {   // motore: come il tasto del nodo; termostato: auto <-> spento
    d["cmd"] = "toggle";
    d["id"] = id;
    d["ch"] = 0;
    std::string s;
    serializeJson(d, s);
    return this->send_json_(s);
  }
  d["cmd"] = "set";
  d["id"] = id;
  d["ch"] = ch;
  d["on"] = !((n->mask >> ch) & 1);
  std::string s;
  serializeJson(d, s);
  return this->send_json_(s);
}

// ============================================================
// Abbinamento
// ============================================================
bool EspNowHome::pair_is_open() const { return this->authed_ && this->pair_open_ && this->pair_seconds_left() > 0; }

int EspNowHome::pair_seconds_left() const {
  int32_t left = (int32_t) (this->pair_until_ - millis());
  return this->pair_open_ && left > 0 ? (left + 999) / 1000 : 0;
}

static std::string type_label(const std::string &t, int channels) {
  if (t == "rele") return channels > 1 ? "Rel\xC3\xA8 " + std::to_string(channels) + " canali" : "Rel\xC3\xA8";
  if (t == "temp/umid") return "Temperatura e umidit\xC3\xA0";
  if (t == "PIR") return "Sensore di movimento";
  if (t == "contatto") return "Contatto porta/finestra";
  return t;
}

std::string EspNowHome::pair_options() const {
  std::string out;
  for (const auto &c : this->cands_) {
    if (!out.empty()) out += '\n';
    out += type_label(c.type, c.channels);
    if (c.mac == this->mac_) out += " di questo pannello";
    else out += " " + c.mac.substr(9);  // ultime cifre del MAC, per distinguerli
    if (!c.known.empty()) out += " (era " + c.known + ")";
  }
  return out;
}

void EspNowHome::pair_start() { this->send_json_("{\"cmd\":\"pair\"}"); }
void EspNowHome::pair_stop() { this->send_json_("{\"cmd\":\"pair_stop\"}"); }

bool EspNowHome::pair_accept(int index, const std::string &name, const std::string &room) {
  if (index < 0 || index >= (int) this->cands_.size()) return false;
  JsonDocument d;
  d["cmd"] = "accept";
  d["n"] = this->cands_[index].n;
  d["name"] = name;
  d["room"] = room;
  std::string s;
  serializeJson(d, s);
  return this->send_json_(s);
}

// ============================================================
// Relè del pannello come dispositivo WiFi di ESP-NOW Home
// ============================================================
void EspNowHome::dev_hello_() {
  if (this->relay_ == nullptr || !this->authed_) return;
  JsonDocument d;
  d["cmd"] = "dev_hello";
  d["mac"] = this->mac_;
  d["type"] = NODE_RELAY;
  d["channels"] = 1;
  std::string s;
  serializeJson(d, s);
  this->send_json_(s);
}

void EspNowHome::dev_state_() {
  if (this->relay_ == nullptr || !this->authed_ || !this->dev_id_) return;
  JsonDocument d;
  d["cmd"] = "dev_state";
  d["mask"] = this->relay_->state ? 1 : 0;
  d["channels"] = 1;
  d["powerOn"] = this->power_on_;
  std::string s;
  serializeJson(d, s);
  this->send_json_(s);
}

// Comando dell'ESP rete per il relè del pannello (dev_cmd): lo esegue, risponde con dev_result (stesso tag) e, se
// è andato bene, manda il nuovo stato. Senza relè configurato (enh_relay) ogni comando è "sconosciuto".
void EspNowHome::dev_command_(uint16_t tag, uint8_t code, uint8_t ch, uint8_t val) {
  uint8_t res = ACK_OK;
  if (this->relay_ == nullptr) {
    res = ACK_ERR_CMD;
  } else {
    switch (code) {
      case CMD_SET:
        if (ch) res = ACK_ERR_ARG;
        else if (val) this->relay_->turn_on();
        else this->relay_->turn_off();
        break;
      case CMD_TOGGLE:
        if (ch) res = ACK_ERR_ARG;
        else this->relay_->toggle();
        break;
      case CMD_GET:
        break;
      case CMD_POWER_ON:
        if (val > POWER_ON_LAST) {
          res = ACK_ERR_ARG;
        } else {
          this->power_on_ = val;
          this->pref_.save(&this->power_on_);
        }
        break;
      case CMD_UNPAIR:
        this->dev_id_ = 0;
        ESP_LOGI(TAG, "Rele' del pannello rimosso da ESP-NOW Home");
        break;
      default:
        res = ACK_ERR_CMD;
    }
  }
  JsonDocument d;
  d["cmd"] = "dev_result";
  d["tag"] = tag;
  d["result"] = res;
  std::string s;
  serializeJson(d, s);
  this->send_json_(s);
  if (res == ACK_OK && code != CMD_UNPAIR) this->dev_state_();
}

void EspNowHome::apply_power_on_() {
  // POWER_ON_LAST: ci pensa il restore_mode dello switch di ESPHome
  if (this->power_on_ == POWER_ON_ON) this->relay_->turn_on();
  else if (this->power_on_ == POWER_ON_OFF) this->relay_->turn_off();
}

}  // namespace esphome::espnow_home
