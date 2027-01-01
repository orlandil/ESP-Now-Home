// ESP-NOW Home — nodo "sensori": riconoscimento e lettura dei sensori (vedi rileva.h)
#if NODE_TYPE == 6
#include "rileva.h"
#include <Wire.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BME280.h>
#include <Adafruit_BME680.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <DHT.h>

// ---------------- Sensori trovati (in memoria RTC: dopo un deep sleep non si cercano di nuovo) ----------------
#ifdef ESP8266
#define RTC_DATA_ATTR      // ESP-01S: sempre acceso, i sensori si cercano a ogni avvio
#endif
struct Found { uint8_t chip; uint8_t addr; };
#define MAX_FOUND 12
#define FOUND_MAGIC 0x53454E53
RTC_DATA_ATTR static struct { uint32_t magic; uint8_t n; uint8_t riprova; Found f[MAX_FOUND]; } det;
// Nessun sensore trovato: non si rinuncia subito (contatto incerto, sensore lento ad accendersi). All'avvio 3 prove a
// 1 s l'una dall'altra; poi, se il nodo è sempre acceso, dopo 1, 5 e 15 minuti; a batteria ai 3 risvegli successivi.
// Un chip trovato che non si prepara si riprova alle 3 letture successive. Se un sensore che c'era manca, l'ESP rete
// lo scrive nello storico ("sensore non risponde").
static const uint32_t RIPROVA_MS[] = {60000, 300000, 900000};
static uint8_t riprovaChip = 0;

static bool onBattery = false;
// pin in uso (sull'ESP-01S si scoprono all'avvio: vedi rileva.h)
static uint8_t sdaPin = SDA_PIN, sclPin = SCL_PIN, dataPin = DATA_PIN;
static bool i2cAttivo = true;
static Adafruit_BMP280 bmp(&Wire);
static Adafruit_BME280 bme;
static Adafruit_BME680 bme680(&Wire);
static OneWire ow(DATA_PIN);
static DallasTemperature ds(&ow);
static DHT* dht = nullptr;
static bool chipReady[MAX_FOUND];

// ---------------- I2C ----------------
static bool i2cPresent(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }
static bool i2cWrite(uint8_t a, const uint8_t* b, size_t n) {
  Wire.beginTransmission(a);
  Wire.write(b, n);
  return Wire.endTransmission() == 0;
}
static bool i2cCmd16(uint8_t a, uint16_t c) { uint8_t b[2] = {(uint8_t)(c >> 8), (uint8_t)c}; return i2cWrite(a, b, 2); }
static bool i2cCmd8(uint8_t a, uint8_t c) { return i2cWrite(a, &c, 1); }
static bool i2cRead(uint8_t a, uint8_t* b, size_t n) {
  if (Wire.requestFrom(a, (uint8_t)n) != n) return false;
  for (size_t k = 0; k < n; k++) b[k] = Wire.read();
  return true;
}
static int readReg(uint8_t a, uint8_t reg) {
  if (!i2cCmd8(a, reg)) return -1;
  uint8_t v;
  return i2cRead(a, &v, 1) ? v : -1;
}
// CRC dei Sensirion e degli AHT: polinomio 0x31, valore iniziale 0xFF (HTU21D: 0x00)
static uint8_t crc8(const uint8_t* d, size_t n, uint8_t c = 0xFF) {
  for (size_t k = 0; k < n; k++) {
    c ^= d[k];
    for (int b = 0; b < 8; b++) c = c & 0x80 ? (c << 1) ^ 0x31 : c << 1;
  }
  return c;
}
// n parole da 16 bit, ognuna seguita dal suo CRC
static bool sensirionWords(const uint8_t* b, int n, uint16_t* w) {
  for (int k = 0; k < n; k++) {
    if (crc8(b + 3 * k, 2) != b[3 * k + 2]) return false;
    w[k] = (b[3 * k] << 8) | b[3 * k + 1];
  }
  return true;
}

// ---------------- Letture dei singoli chip ----------------
struct Vals { bool has[M_COUNT]; int32_t v[M_COUNT]; };
static void put(Vals& r, uint8_t k, float x, float scale) { r.has[k] = true; r.v[k] = lroundf(x * scale); }

// AHT10 / AHT20: misura 0xAC 0x33 0x00, 80 ms, 6 byte (+ CRC sull'AHT20)
static bool ahtMeasure(uint8_t a, uint8_t* d) {
  const uint8_t m[] = {0xAC, 0x33, 0x00};
  if (!i2cWrite(a, m, 3)) return false;
  delay(80);
  for (int k = 0; k < 5; k++) {
    if (!i2cRead(a, d, 7)) return false;
    if (!(d[0] & 0x80)) return true;   // non più occupato
    delay(20);
  }
  return false;
}
static void ahtInit(uint8_t a) {
  int st = -1;
  uint8_t s;
  if (i2cRead(a, &s, 1)) st = s;
  if (st < 0 || !(st & 0x08)) {          // non calibrato: inizializzazione (AHT20 0xBE, AHT10 0xE1)
    const uint8_t i20[] = {0xBE, 0x08, 0x00}, i10[] = {0xE1, 0x08, 0x00};
    if (!i2cWrite(a, i20, 3)) i2cWrite(a, i10, 3);
    delay(10);
  }
}
static bool ahtRead(uint8_t a, Vals& r) {
  uint8_t d[7];
  if (!ahtMeasure(a, d)) return false;
  uint32_t h = ((uint32_t)d[1] << 12) | (d[2] << 4) | (d[3] >> 4);
  uint32_t t = ((uint32_t)(d[3] & 0x0F) << 16) | (d[4] << 8) | d[5];
  put(r, M_HUM, h * 100.0f / 1048576.0f, 100);
  put(r, M_TEMP, t * 200.0f / 1048576.0f - 50, 100);
  return true;
}

static bool sht3xRead(uint8_t a, Vals& r) {
  if (!i2cCmd16(a, 0x2400)) return false;   // singola, alta ripetibilità, senza clock stretching
  delay(16);
  uint8_t b[6]; uint16_t w[2];
  if (!i2cRead(a, b, 6) || !sensirionWords(b, 2, w)) return false;
  put(r, M_TEMP, -45 + 175.0f * w[0] / 65535, 100);
  put(r, M_HUM, 100.0f * w[1] / 65535, 100);
  return true;
}

static bool sht4xRead(uint8_t a, Vals& r) {
  if (!i2cCmd8(a, 0xFD)) return false;      // alta precisione
  delay(10);
  uint8_t b[6]; uint16_t w[2];
  if (!i2cRead(a, b, 6) || !sensirionWords(b, 2, w)) return false;
  put(r, M_TEMP, -45 + 175.0f * w[0] / 65535, 100);
  put(r, M_HUM, constrain(-6 + 125.0f * w[1] / 65535, 0.0f, 100.0f), 100);
  return true;
}

static bool htuWord(uint8_t a, uint8_t cmd, uint16_t& v, int ms) {
  if (!i2cCmd8(a, cmd)) return false;
  delay(ms);
  uint8_t b[3];
  if (!i2cRead(a, b, 3) || crc8(b, 2, 0x00) != b[2]) return false;
  v = ((b[0] << 8) | b[1]) & 0xFFFC;
  return true;
}
static bool htuRead(uint8_t a, Vals& r) {
  uint16_t t, h;
  if (!htuWord(a, 0xF3, t, 55) || !htuWord(a, 0xF5, h, 20)) return false;
  put(r, M_TEMP, -46.85f + 175.72f * t / 65536, 100);
  put(r, M_HUM, constrain(-6 + 125.0f * h / 65536, 0.0f, 100.0f), 100);
  return true;
}

static bool bh1750Read(uint8_t a, Vals& r) {
  if (!i2cCmd8(a, 0x01) || !i2cCmd8(a, 0x20)) return false;   // accensione, una misura ad alta risoluzione
  delay(180);
  uint8_t b[2];
  if (!i2cRead(a, b, 2)) return false;
  put(r, M_LUX, ((b[0] << 8) | b[1]) / 1.2f, 10);
  return true;
}

// SCD40/41: misura periodica ogni 5 s avviata al riconoscimento; qui si legge l'ultima se è pronta
static bool scdRead(uint8_t a, Vals& r) {
  uint8_t b[9]; uint16_t w[3];
  if (!i2cCmd16(a, 0xE4B8)) return false;   // dato pronto?
  delay(1);
  if (!i2cRead(a, b, 3) || !sensirionWords(b, 1, w) || !(w[0] & 0x07FF)) return false;
  if (!i2cCmd16(a, 0xEC05)) return false;
  delay(1);
  if (!i2cRead(a, b, 9) || !sensirionWords(b, 3, w)) return false;
  if (w[0]) r.has[M_CO2] = true, r.v[M_CO2] = w[0];
  put(r, M_TEMP, -45 + 175.0f * w[1] / 65536, 100);
  put(r, M_HUM, 100.0f * w[2] / 65536, 100);
  return true;
}

#if HAS_MIC
// ---------------- Microfono MAX4466 ----------------
static uint32_t micSum = 0, micBlocks = 0, micPeak = 0;   // livelli in % × 10
static uint16_t micBlock(uint16_t samples) {
  int32_t sum = 0, sq = 0;
  static int16_t buf[256];
  if (samples > 256) samples = 256;
  for (int k = 0; k < samples; k++) { buf[k] = analogRead(MIC_PIN); sum += buf[k]; }
  int32_t mean = sum / samples;
  for (int k = 0; k < samples; k++) { int32_t d = buf[k] - mean; sq += d * d; }
  float rms = sqrtf((float)sq / samples);
  return (uint16_t)min(1000.0f, rms / 1448.0f * 1000);  // 1448 = valore efficace di una sinusoide a fondo scala
}
static void micSample(uint32_t ms) {
  uint32_t t0 = millis();
  do {
    uint16_t l = micBlock(256);
    micSum += l; micBlocks++;
    if (l > micPeak) micPeak = l;
  } while (millis() - t0 < ms);
}
static bool micDetect() {
  uint32_t lo = 0, hi = 0;
  pinMode(MIC_PIN, INPUT_PULLDOWN); delay(5);
  for (int k = 0; k < 16; k++) lo += analogReadMilliVolts(MIC_PIN);
  pinMode(MIC_PIN, INPUT_PULLUP); delay(5);
  for (int k = 0; k < 16; k++) hi += analogReadMilliVolts(MIC_PIN);
  pinMode(MIC_PIN, INPUT);
  lo /= 16; hi /= 16;
  return lo > 900 && hi < 2400 && hi - lo < 300;     // fermo a metà: c'è un'uscita attiva
}
#endif

// ---------------- Riconoscimento ----------------
static void add(uint8_t chip, uint8_t addr) {
  if (det.n < MAX_FOUND) det.f[det.n++] = {chip, addr};
}

static void detectI2c();
static void detectFilo();

static void detect() {
  det.n = 0;
  if (i2cAttivo) detectI2c();
  detectFilo();
#if HAS_MIC
  if (micDetect()) add(CHIP_MAX4466, 0);
#endif
#ifdef MICS_PIN
  if (onBattery) Serial.println("MiCS-5524 impostato ma ignorato: a batteria il riscaldatore consumerebbe troppo");
  else add(CHIP_MICS5524, 0);                     // non si riconosce da solo: c'è perché è stato compilato con MICS_PIN
#endif
  det.magic = FOUND_MAGIC;
}

static void detectI2c() {
  if (i2cPresent(0x38)) {                          // AHT10 / AHT20: l'AHT20 aggiunge un CRC giusto
    ahtInit(0x38);
    uint8_t d[7];
    if (ahtMeasure(0x38, d)) add(crc8(d, 6) == d[6] ? CHIP_AHT20 : CHIP_AHT10, 0x38);
  }
  if (i2cPresent(0x44)) {                          // SHT4x (numero di serie con CRC) o SHT3x (registro di stato)
    uint8_t b[6]; uint16_t w[2];
    if (i2cCmd8(0x44, 0x89) && (delay(2), i2cRead(0x44, b, 6)) && sensirionWords(b, 2, w)) add(CHIP_SHT4X, 0x44);
    else if (i2cCmd16(0x44, 0xF32D) && i2cRead(0x44, b, 3) && sensirionWords(b, 1, w)) add(CHIP_SHT3X, 0x44);
  }
  if (i2cPresent(0x45)) {
    uint8_t b[3]; uint16_t w;
    if (i2cCmd16(0x45, 0xF32D) && i2cRead(0x45, b, 3) && sensirionWords(b, 1, &w)) add(CHIP_SHT3X, 0x45);
  }
  if (i2cPresent(0x40)) {                          // HTU21D / SHT21 / Si7021: registro utente dopo il reset
    i2cCmd8(0x40, 0xFE); delay(15);
    int u = readReg(0x40, 0xE7);
    if (u == 0x02 || u == 0x3A) add(CHIP_HTU21D, 0x40);
  }
  for (uint8_t a : {0x76, 0x77}) {                 // Bosch: registro 0xD0 = identità del chip
    if (!i2cPresent(a)) continue;
    int id = readReg(a, 0xD0);
    if (id == 0x58) add(CHIP_BMP280, a);
    else if (id == 0x60) add(CHIP_BME280, a);
    else if (id == 0x61) add(CHIP_BME680, a);
  }
  for (uint8_t a : {0x23, 0x5C}) {
    Vals r = {};
    if (i2cPresent(a) && bh1750Read(a, r)) add(CHIP_BH1750, a);
  }
  if (i2cPresent(0x62)) {                          // SCD4x: ferma la misura periodica, numero di serie con CRC
    i2cCmd16(0x62, 0x3F86); delay(500);
    uint8_t b[9]; uint16_t w[3];
    if (i2cCmd16(0x62, 0x3682) && (delay(2), i2cRead(0x62, b, 9)) && sensirionWords(b, 3, w)) {
      if (onBattery) Serial.println("SCD4x trovato ma ignorato: a batteria consumerebbe troppo");
      else add(CHIP_SCD4X, 0x62);
    }
  }
}

// un filo su dataPin: prima il DS18B20, altrimenti il DHT. true = trovato
static bool filoSu(uint8_t pin) {
  dataPin = pin;
  ow.begin(pin);
  ds.begin();
  if (ds.getDeviceCount() > 0) { add(CHIP_DS18B20, 0); return true; }
  for (uint8_t t : {DHT22, DHT11}) {
    DHT d(pin, t);
    d.begin();
    delay(2100);                                   // il DHT vuole 2 s tra una lettura e l'altra
    if (!isnan(d.readTemperature(false, true)) && !isnan(d.readHumidity())) { add(t == DHT22 ? CHIP_DHT22 : CHIP_DHT11, t); return true; }
  }
  return false;
}

static void detectFilo() {
#ifdef ESP8266
  if (det.n) return;                               // I2C trovato: GPIO0 e GPIO2 sono già presi
  for (uint8_t pin : {(uint8_t)DATA_PIN, (uint8_t)(DATA_PIN == 2 ? 0 : 2)})
    if (filoSu(pin)) return;
  dataPin = DATA_PIN;
#else
  filoSu(DATA_PIN);
#endif
}

// Prepara i chip che hanno bisogno di una configurazione (a ogni avvio, anche dopo un deep sleep)
static void setupChips() {
  for (int k = 0; k < det.n; k++) {
    if (chipReady[k]) continue;                    // già pronto (si ripassa solo per quelli non pronti)
    Found& f = det.f[k];
    bool ok = true;
    switch (f.chip) {
      case CHIP_AHT10: case CHIP_AHT20: ahtInit(f.addr); break;
      case CHIP_BMP280:
        ok = bmp.begin(f.addr);
        if (ok) bmp.setSampling(onBattery ? Adafruit_BMP280::MODE_FORCED : Adafruit_BMP280::MODE_NORMAL,
                                Adafruit_BMP280::SAMPLING_X2, Adafruit_BMP280::SAMPLING_X16,
                                Adafruit_BMP280::FILTER_X4, Adafruit_BMP280::STANDBY_MS_1000);
        break;
      case CHIP_BME280:
        ok = bme.begin(f.addr, &Wire);
        if (ok) bme.setSampling(onBattery ? Adafruit_BME280::MODE_FORCED : Adafruit_BME280::MODE_NORMAL,
                                Adafruit_BME280::SAMPLING_X2, Adafruit_BME280::SAMPLING_X16, Adafruit_BME280::SAMPLING_X1,
                                Adafruit_BME280::FILTER_X4, Adafruit_BME280::STANDBY_MS_1000);
        break;
      case CHIP_BME680:
        ok = bme680.begin(f.addr);
        if (ok) {
          bme680.setTemperatureOversampling(BME680_OS_8X);
          bme680.setHumidityOversampling(BME680_OS_2X);
          bme680.setPressureOversampling(BME680_OS_4X);
          bme680.setIIRFilterSize(BME680_FILTER_SIZE_3);
          bme680.setGasHeater(320, 150);
        }
        break;
      case CHIP_SCD4X: ok = i2cCmd16(0x62, 0x21B1); break;   // misura periodica (ogni 5 s)
      case CHIP_DS18B20: ds.begin(); ds.setResolution(11); ds.setWaitForConversion(true); break;
      case CHIP_DHT22: case CHIP_DHT11:
        dht = new DHT(dataPin, f.chip == CHIP_DHT22 ? DHT22 : DHT11);
        dht->begin();
        break;
#if HAS_MIC
      case CHIP_MAX4466: pinMode(MIC_PIN, INPUT); analogSetPinAttenuation(MIC_PIN, ADC_11db); break;
#endif
#ifdef MICS_PIN
      case CHIP_MICS5524: pinMode(MICS_PIN, INPUT); analogSetPinAttenuation(MICS_PIN, ADC_11db); break;
#endif
    }
    chipReady[k] = ok;
  }
}

// c'è qualcuno sull'I2C? (indirizzi dei sensori riconosciuti)
static bool i2cQualcuno() {
  for (uint8_t a : {0x38, 0x44, 0x45, 0x40, 0x76, 0x77, 0x23, 0x5C, 0x62})
    if (i2cPresent(a)) return true;
  return false;
}

static void i2cAvvia(uint8_t sda, uint8_t scl) {
  sdaPin = sda;
  sclPin = scl;
  Wire.begin(sda, scl);
  Wire.setClock(100000);
#ifdef ESP8266
  Wire.setClockStretchLimit(150000);               // µs: l'SCD4x e gli HTU allungano il clock
#else
  Wire.setTimeOut(50);
#endif
}

static void scegliI2c() {
  i2cAttivo = true;
  i2cAvvia(SDA_PIN, SCL_PIN);
#ifdef ESP8266
  // modulo già cablato: si prova anche con SDA e SCL scambiati; se nessuno risponde i pin restano per il filo
  if (!i2cQualcuno()) {
    i2cAvvia(SCL_PIN, SDA_PIN);
    if (!i2cQualcuno()) i2cAttivo = false;
  }
#endif
}

void sensorsBegin(bool battery, bool cold) {
  onBattery = battery;
  scegliI2c();
  if (cold || det.magic != FOUND_MAGIC) {
    Serial.println("Cerco i sensori...");
    detect();
    for (int t = 1; t < 3 && !det.n; t++) {
      delay(1000);
      Serial.printf("Cerco i sensori: tentativo %d di 3\n", t + 1);
      scegliI2c();
      detect();
    }
    det.riprova = 0;
    sensorsPrintFound();
  } else if (!det.n && battery && det.riprova < 3) {   // risveglio dal deep sleep senza sensori: si riprova
    det.riprova++;
    Serial.printf("Cerco i sensori (risveglio %u di 3)\n", det.riprova);
    scegliI2c();
    detect();
    sensorsPrintFound();
  }
  setupChips();
}

uint8_t sensorsCount() { return det.n; }

// Stampa sulla seriale i sensori riconosciuti all'avvio con indirizzo e pin, oppure dove collegarli se non ce n'è.
void sensorsPrintFound() {
  if (!det.n) {
#ifdef ESP8266
    Serial.println("Nessun sensore trovato: controlla i collegamenti (I2C su GPIO0/GPIO2 in un verso o nell'altro, "
                   "DS18B20 o DHT su GPIO2 o GPIO0)");
#else
    Serial.println("Nessun sensore trovato: controlla i collegamenti (I2C su GPIO" ENH_STR(SDA_PIN) "/" ENH_STR(SCL_PIN)
                   ", sonda su GPIO" ENH_STR(DATA_PIN) ", microfono su GPIO" ENH_STR(MIC_PIN) ")");
#endif
#ifdef MICS_PIN
  Serial.println("MiCS-5524 su GPIO" ENH_STR(MICS_PIN) ": prima misura 3 minuti dopo l'accensione");
#endif
    return;
  }
  Serial.print("Sensori:");
  bool filo = false;
  for (int k = 0; k < det.n; k++) {
    uint8_t ch = det.f[k].chip;
    Serial.printf(" %s", chipName(ch));
    if (det.f[k].addr && ch != CHIP_DHT22 && ch != CHIP_DHT11) Serial.printf("(0x%02X)", det.f[k].addr);
    filo |= ch == CHIP_DS18B20 || ch == CHIP_DHT22 || ch == CHIP_DHT11;
  }
  if (det.n > (filo ? 1 : 0)) Serial.printf("  I2C: SDA GPIO%u, SCL GPIO%u", sdaPin, sclPin);
  if (filo) Serial.printf("  filo: GPIO%u", dataPin);
  Serial.println();
}

// Priorità per le misure che più chip possono dare (il primo che ha letto vince)
static const uint8_t PRIO_TEMP[] = {CHIP_SHT4X, CHIP_SHT3X, CHIP_HTU21D, CHIP_AHT20, CHIP_AHT10, CHIP_BME280,
                                    CHIP_BME680, CHIP_SCD4X, CHIP_DHT22, CHIP_BMP280, CHIP_DHT11, CHIP_DS18B20};
static const uint8_t PRIO_HUM[] = {CHIP_SHT4X, CHIP_SHT3X, CHIP_HTU21D, CHIP_AHT20, CHIP_AHT10, CHIP_BME280,
                                   CHIP_BME680, CHIP_DHT22, CHIP_SCD4X, CHIP_DHT11};

uint8_t sensorsRead(Measure* out) {
  if (!det.n && !onBattery && det.riprova < 3 && millis() >= RIPROVA_MS[det.riprova]) {
    det.riprova++;
    Serial.printf("Cerco i sensori (nuovo tentativo %u di 3)\n", det.riprova);
    scegliI2c();
    detect();
    sensorsPrintFound();
    memset(chipReady, 0, sizeof(chipReady));
    setupChips();
  }
  bool manca = false;
  for (int k = 0; k < det.n; k++) manca |= !chipReady[k];
  if (manca && riprovaChip < 3) { riprovaChip++; setupChips(); }
  Vals v[MAX_FOUND] = {};
  for (int k = 0; k < det.n; k++) {
    if (!chipReady[k]) continue;
    Found& f = det.f[k];
    Vals& r = v[k];
    switch (f.chip) {
      case CHIP_AHT10: case CHIP_AHT20: ahtRead(f.addr, r); break;
      case CHIP_SHT3X: sht3xRead(f.addr, r); break;
      case CHIP_SHT4X: sht4xRead(f.addr, r); break;
      case CHIP_HTU21D: htuRead(f.addr, r); break;
      case CHIP_BH1750: bh1750Read(f.addr, r); break;
      case CHIP_SCD4X: scdRead(f.addr, r); break;
      case CHIP_BMP280:
        if (onBattery) bmp.takeForcedMeasurement();
        { float t = bmp.readTemperature(), p = bmp.readPressure();
          if (!isnan(t) && p > 30000) { put(r, M_TEMP, t, 100); put(r, M_PRESS, p, 1); } }
        break;
      case CHIP_BME280:
        if (onBattery) bme.takeForcedMeasurement();
        { float t = bme.readTemperature(), h = bme.readHumidity(), p = bme.readPressure();
          if (!isnan(t) && p > 30000) { put(r, M_TEMP, t, 100); put(r, M_HUM, h, 100); put(r, M_PRESS, p, 1); } }
        break;
      case CHIP_BME680:
        if (bme680.performReading()) {
          put(r, M_TEMP, bme680.temperature, 100); put(r, M_HUM, bme680.humidity, 100);
          put(r, M_PRESS, bme680.pressure, 1);
          if (bme680.gas_resistance > 0) put(r, M_GAS, bme680.gas_resistance, 1);
        }
        break;
      case CHIP_DS18B20: {
        ds.requestTemperatures();
        float t = ds.getTempCByIndex(0);
        if (t != DEVICE_DISCONNECTED_C && t > -55 && t < 125) put(r, M_TEMP, t, 100);
        break;
      }
      case CHIP_DHT22: case CHIP_DHT11:
        if (dht) {
          float t = dht->readTemperature(), h = dht->readHumidity();
          if (!isnan(t) && !isnan(h)) { put(r, M_TEMP, t, 100); put(r, M_HUM, h, 100); }
        }
        break;
#ifdef MICS_PIN
      case CHIP_MICS5524: {
        if (millis() < MICS_WARMUP_MS) break;     // riscaldatore ancora freddo
        uint32_t mv = 0;
        for (int k = 0; k < 16; k++) mv += analogReadMilliVolts(MICS_PIN);
        float vout = mv / 16.0f * MICS_DIV;       // tensione all'uscita del modulo
        if (vout < 20 || vout >= MICS_VCC - 20) break;   // scollegato o fuori scala
        put(r, M_GAS, (float)MICS_RL * (MICS_VCC - vout) / vout, 1);   // Rs = RL · (Vcc − Vout) / Vout
        break;
      }
#endif
#if HAS_MIC
      case CHIP_MAX4466:
        if (onBattery) micSample(200);
        if (micBlocks) {
          r.has[M_SOUND] = true; r.v[M_SOUND] = micSum / micBlocks;
          r.has[M_SOUND_PEAK] = true; r.v[M_SOUND_PEAK] = micPeak;
          micSum = micBlocks = micPeak = 0;
        }
        break;
#endif
    }
  }

  // una misura per tipo
  uint8_t n = 0;
  auto pick = [&](uint8_t kind, uint8_t asKind, const uint8_t* prio, size_t np) {
    for (size_t p = 0; p < np; p++)
      for (int k = 0; k < det.n; k++)
        if (det.f[k].chip == prio[p] && v[k].has[kind]) { out[n++] = {asKind, det.f[k].chip, v[k].v[kind]}; return det.f[k].chip; }
    return (uint8_t)CHIP_NONE;
  };
  uint8_t tChip = pick(M_TEMP, M_TEMP, PRIO_TEMP, sizeof(PRIO_TEMP));
  pick(M_HUM, M_HUM, PRIO_HUM, sizeof(PRIO_HUM));
  if (tChip != CHIP_DS18B20) {                    // DS18B20 insieme a un altro sensore: seconda temperatura
    static const uint8_t ds18[] = {CHIP_DS18B20};
    pick(M_TEMP, M_TEMP2, ds18, 1);
  }
  for (uint8_t kind : {M_PRESS, M_LUX, M_CO2, M_SOUND, M_SOUND_PEAK, M_GAS})
    for (int k = 0; k < det.n; k++)
      if (v[k].has[kind]) { out[n++] = {kind, det.f[k].chip, v[k].v[kind]}; break; }
  return n;
}

void sensorsTick() {
#if HAS_MIC
  static uint32_t last = 0;
  if (onBattery || millis() - last < 20) return;
  last = millis();
  for (int k = 0; k < det.n; k++)
    if (det.f[k].chip == CHIP_MAX4466) {
      uint16_t l = micBlock(128);
      micSum += l; micBlocks++;
      if (l > micPeak) micPeak = l;
      return;
    }
#endif
}

// "Cerca di nuovo i sensori" dalla diagnosi: ricerca completa subito (anche se i tentativi sono finiti)
void sensorsRiprova() {
  Serial.println("Cerco i sensori (chiesto dalla diagnosi)");
  scegliI2c();
  detect();
  sensorsPrintFound();
  memset(chipReady, 0, sizeof(chipReady));
  riprovaChip = 0;
  setupChips();
}

int sensorsDiag(char* b, size_t n) {
  int k = snprintf(b, n, "Sensori:");
  if (!det.n) k += snprintf(b + k, n - k, " NESSUNO");
  for (int j = 0; j < det.n && k < (int)n - 24; j++)
    k += snprintf(b + k, n - k, " %s%s", chipName(det.f[j].chip), chipReady[j] ? "" : "(NON PRONTO)");
  if (k < (int)n) k += snprintf(b + k, n - k, "\nI2C: SDA %u SCL %u%s; ricerche dopo l'avvio %u di 3", sdaPin, sclPin,
                                i2cAttivo ? "" : " (nessuno)", det.riprova);
  return min(k, (int)n - 1);
}

#endif
