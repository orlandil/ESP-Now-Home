// ESP-NOW Home — nodo termostato (NODE_TYPE 8): un relè che si accende e si spegne da solo in base a una temperatura.
// Incluso da main.cpp: fornisce gli stessi agganci del nodo relè (hwBegin, execCmd, buildState, ...).
//
// La temperatura non la misura il nodo: la manda l'ESP rete (CMD_TEMP), presa dal sensore scelto nella pagina
// (Modifica -> Termostato), ogni minuto e a ogni cambio. La decisione invece la prende il nodo: se l'ESP rete,
// la radio o il sensore smettono di rispondere, dopo 5 minuti senza temperatura il relè si spegne da solo.
//
// Collegamenti (ESP32-C3 Super Mini o DevKitM-1), modificabili con build_flags:
//   RELAY_PINS    GPIO del relè (si usa il primo)  (predefinito 4)
//   RELAY_ACTIVE  livello che accende il relè      (predefinito HIGH)
//
// Modi: spento, automatico, sempre acceso. Automatico, riscaldamento (soglia 20, isteresi 0,5):
//   si accende a 19,5 °C o meno, si spegne quando arriva a 20 °C. Raffrescamento: si accende a 20,5, si spegne a 20.
// Fra un cambio e l'altro del relè passa almeno 1 minuto (caldaie e compressori non amano gli scatti ravvicinati);
// lo spegnimento per temperatura mancante e i comandi dell'utente (modo, soglia) valgono subito.
// Modo, soglia, isteresi e riscalda/raffresca restano in NVS: dopo un blackout il nodo riparte com'era
// (con il relè spento finché non arriva la prima temperatura).
// Tasto BOOT: pressione breve = automatico <-> spento; 5 s = dimentica l'abbinamento.
#pragma once

#define TEMP_TIMEOUT_MS  (5 * 60000UL)   // senza temperatura per 5 min: relè spento
#define MIN_SWITCH_MS    60000UL         // almeno 1 min fra due cambi decisi dalla temperatura
#define SET_MIN_C10      (-200)          // soglia da -20 a 90 °C
#define SET_MAX_C10      900

static const uint8_t relayPins[] = {RELAY_PINS};
static const uint8_t RELAY_PIN = relayPins[0];

static uint8_t  tMode = TM_AUTO;
static int16_t  tSet = 200;              // 20,0 °C
static uint8_t  tHyst = 5;               // 0,5 °C
static bool     tCool = false;
static int16_t  tTemp = TEMP_NONE;
static uint32_t tTempAt = 0;             // millis dell'ultima temperatura
static bool     tOn = false;
static uint32_t tSwitchedAt = 0;         // millis dell'ultimo cambio del relè (0 = mai)
static bool     tCfgDirty = false;       // da salvare in NVS (persistState)

static bool tempOk() { return tTemp != TEMP_NONE && millis() - tTempAt < TEMP_TIMEOUT_MS; }

static void setRelay(bool on) {
  if (on == tOn) return;
  tOn = on;
  tSwitchedAt = millis();
  if (!tSwitchedAt) tSwitchedAt = 1;
  digitalWrite(RELAY_PIN, on ? RELAY_ACTIVE : !RELAY_ACTIVE);
  Serial.printf("termostato: rele' %s\n", on ? "ACCESO" : "spento");
  stateDirty = true;
}

// force = decisione chiesta dall'utente (modo, soglia...): niente attesa di 1 minuto
static void evaluate(bool force) {
  bool want;
  if (tMode == TM_OFF) want = false;
  else if (tMode == TM_ON) want = true;
  else if (!tempOk()) want = false;            // niente temperatura: spento, sempre e subito
  else if (!tCool) want = tOn ? tTemp < tSet : tTemp <= tSet - tHyst;
  else want = tOn ? tTemp > tSet : tTemp >= tSet + tHyst;
  if (want == tOn) return;
  bool safety = tMode == TM_AUTO && !tempOk();
  if (!force && !safety && tSwitchedAt && millis() - tSwitchedAt < MIN_SWITCH_MS) return;
  setRelay(want);
}

static void persistState() {
  if (!tCfgDirty) return;
  tCfgDirty = false;
  prefs.putUChar("tmode", tMode);
  prefs.putShort("tset", tSet);
  prefs.putUChar("thyst", tHyst);
  prefs.putBool("tcool", tCool);
}

static void hwBegin() {
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, !RELAY_ACTIVE);   // spento finché non arriva una temperatura
  tMode = prefs.getUChar("tmode", TM_AUTO);
  if (tMode > TM_ON) tMode = TM_AUTO;
  tSet = constrain(prefs.getShort("tset", 200), SET_MIN_C10, SET_MAX_C10);
  tHyst = constrain(prefs.getUChar("thyst", 5), 1, 50);
  tCool = prefs.getBool("tcool", false);
  evaluate(true);   // "sempre acceso" riparte acceso
}

static void hwPoll() {
  static bool wasOk = false;
  bool ok = tempOk();
  if (ok != wasOk) { wasOk = ok; stateDirty = true; if (!ok && tTemp != TEMP_NONE) Serial.println("termostato: nessuna temperatura da 5 minuti"); }
  evaluate(false);
}

static const char* modeName(uint8_t m) { return m == TM_OFF ? "spento" : m == TM_ON ? "sempre acceso" : "automatico"; }

static void printState() {
  Serial.printf("termostato: %s, %s, soglia %.1f, isteresi %.1f, rele' %s, temperatura ",
                modeName(tMode), tCool ? "raffresca" : "riscalda", tSet / 10.0, tHyst / 10.0, tOn ? "ACCESO" : "spento");
  if (tempOk()) Serial.printf("%.1f\n", tTemp / 10.0);
  else Serial.println("non disponibile");
}

static void setMode(uint8_t m) {
  if (m == tMode) return;
  tMode = m;
  tCfgDirty = stateDirty = true;
  evaluate(true);
}

// Comandi del termostato: SET/TOGGLE = auto/spento, GET, TEMP = temperatura dalla sorgente (dall'ESP rete),
// SETPOINT, THERMO = modo / isteresi / raffrescamento. Ogni cambio rivaluta il relè (evaluate) e si salva in NVS.
static uint8_t execCmd(const CmdPayload& c) {
  switch (c.code) {
    case CMD_SET:
      if (c.channel) return ACK_ERR_ARG;
      setMode(c.value ? TM_AUTO : TM_OFF);
      return ACK_OK;
    case CMD_TOGGLE:
      if (c.channel) return ACK_ERR_ARG;
      setMode(tMode == TM_OFF ? TM_AUTO : TM_OFF);
      return ACK_OK;
    case CMD_GET:
      stateDirty = true;
      return ACK_OK;
    case CMD_TEMP: {
      int16_t t = cmdValue16(c);
      bool wasOk = tempOk();
      if (t == TEMP_NONE) { tTemp = TEMP_NONE; tTempAt = 0; }
      else { tTemp = t; tTempAt = millis(); if (!tTempAt) tTempAt = 1; }
      if (tempOk() != wasOk) stateDirty = true;
      evaluate(false);
      return ACK_OK;
    }
    case CMD_SETPOINT: {
      int16_t s = cmdValue16(c);
      if (s < SET_MIN_C10 || s > SET_MAX_C10) return ACK_ERR_ARG;
      if (s != tSet) { tSet = s; tCfgDirty = stateDirty = true; evaluate(true); }
      return ACK_OK;
    }
    case CMD_THERMO:
      if (c.channel == TC_MODE) {
        if (c.value > TM_ON) return ACK_ERR_ARG;
        setMode(c.value);
      } else if (c.channel == TC_HYST) {
        if (c.value < 1 || c.value > 50) return ACK_ERR_ARG;
        if (c.value != tHyst) { tHyst = c.value; tCfgDirty = stateDirty = true; evaluate(true); }
      } else if (c.channel == TC_COOL) {
        if (c.value > 1) return ACK_ERR_ARG;
        if ((bool)c.value != tCool) { tCool = c.value; tCfgDirty = stateDirty = true; evaluate(true); }
      } else {
        return ACK_ERR_ARG;
      }
      return ACK_OK;
  }
  return ACK_ERR_CMD;
}

static uint8_t buildState(uint8_t* out) {
  ThermoState s;
  s.on = tOn;
  s.mode = tMode;
  s.flags = (tCool ? TF_COOL : 0) | (tempOk() ? TF_TEMP_OK : 0);
  s.temp_c10 = tempOk() ? tTemp : TEMP_NONE;
  s.set_c10 = tSet;
  s.hyst_c10 = tHyst;
  memcpy(out, &s, sizeof(s));
  return sizeof(s);
}

static void buttonShort() {
  setMode(tMode == TM_OFF ? TM_AUTO : TM_OFF);
  persistState();
  printState();
}

// Console seriale: auto, off, on, soglia <°C>, isteresi <°C>, riscalda, raffresca, temp <°C> (prova senza ESP rete)
static bool consoleCmd(const char* cmd, const char* a1) {
  CmdPayload c = {};
  auto v16 = [&](float v) { int16_t x = lroundf(v * 10); c.channel = (uint16_t)x >> 8; c.value = x & 0xFF; };
  if (!strcmp(cmd, "auto")) { c.code = CMD_THERMO; c.channel = TC_MODE; c.value = TM_AUTO; }
  else if (!strcmp(cmd, "off")) { c.code = CMD_THERMO; c.channel = TC_MODE; c.value = TM_OFF; }
  else if (!strcmp(cmd, "on")) { c.code = CMD_THERMO; c.channel = TC_MODE; c.value = TM_ON; }
  else if (!strcmp(cmd, "soglia") && a1) { c.code = CMD_SETPOINT; v16(atof(a1)); }
  else if (!strcmp(cmd, "isteresi") && a1) { c.code = CMD_THERMO; c.channel = TC_HYST; c.value = constrain(lroundf(atof(a1) * 10), 0L, 255L); }
  else if (!strcmp(cmd, "riscalda")) { c.code = CMD_THERMO; c.channel = TC_COOL; c.value = 0; }
  else if (!strcmp(cmd, "raffresca")) { c.code = CMD_THERMO; c.channel = TC_COOL; c.value = 1; }
  else if (!strcmp(cmd, "temp") && a1) { c.code = CMD_TEMP; v16(atof(a1)); }
  else return false;
  bool ok = execCmd(c) == ACK_OK;
  persistState();
  if (ok) printState();
  else Serial.println("valore non valido");
  return true;
}
#define CONSOLE_HELP "comandi: stato, azzera, reset, auto, off, on, soglia <C>, isteresi <C>, riscalda, raffresca, temp <C>"

static const HelloPayload helloInfo = {NODE_THERMO, 1, CAP_BUTTON, FW_VERSION};
static const char FW_ID[] = ENH_FW_ID("nodo", NODE_TYPE, 0);
