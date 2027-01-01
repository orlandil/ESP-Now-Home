// Nomi e unità dei tipi di nodo, delle misure e dei chip: niente cifratura né librerie, così li usa anche il
// firmware ESP8266 (src/esp01s/nomi.cpp include questo file: lì lib/protocol non viene compilata).
#include "protocol.h"

const char* nodeTypeName(uint8_t t) {
  switch (t) {
    case NODE_RELAY: return "rele";
    case NODE_TEMP_HUM: return "temp/umid";
    case NODE_PIR: return "PIR";
    case NODE_CONTACT: return "contatto";
    case NODE_CAMERA: return "telecamera";
    case NODE_SENSORS: return "sensori";
    case NODE_MOTOR: return "motore";
    case NODE_THERMO: return "termostato";
    case NODE_PRINTER: return "stampante 3D";
    default: return "?";
  }
}

const char* measKey(uint8_t kind) {
  static const char* k[] = {"?", "temp", "hum", "press", "lux", "co2", "sound", "soundPeak", "gas", "temp2",
                            "power", "energy", "current", "voltage"};
  return kind < M_COUNT ? k[kind] : "?";
}

float measValue(uint8_t kind, int32_t v) {
  switch (kind) {
    case M_TEMP: case M_TEMP2: case M_HUM: case M_PRESS: return v / 100.0f;   // °C, %, hPa
    case M_LUX: case M_SOUND: case M_SOUND_PEAK: case M_POWER: case M_VOLTAGE: return v / 10.0f;
    case M_GAS: case M_ENERGY: case M_CURRENT: return v / 1000.0f;           // kΩ, kWh, A
    default: return (float)v;                                                // ppm
  }
}

const char* chipName(uint8_t chip) {
  static const char* n[] = {"?", "AHT10", "AHT20", "BMP280", "BME280", "BME680", "SHT3x", "SHT4x", "HTU21D",
                            "BH1750", "SCD4x", "DS18B20", "DHT22", "DHT11", "MAX4466", "MiCS-5524", "Home Assistant", "Tuya", "Shelly"};
  return chip < CHIP_COUNT ? n[chip] : "?";
}
