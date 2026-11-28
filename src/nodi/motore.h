// ESP-NOW Home — nodo motore (NODE_TYPE 7): motore passo-passo 28BYJ-48 5 V con driver ULN2003.
// Incluso da main.cpp: fornisce gli stessi agganci del nodo relè (hwBegin, execCmd, buildState, ...).
//
// Collegamenti (ESP32-C3 Super Mini o DevKitM-1), modificabili con build_flags:
//   MOTOR_PINS    IN1, IN2, IN3, IN4 del driver ULN2003     (predefinito 4, 5, 6, 7)
//   ENDSTOP_PIN   finecorsa facoltativo sullo 0 %, verso GND  (predefinito -1 = nessuno; es. -DENDSTOP_PIN=3)
//   Il driver va alimentato a 5 V (+ e − della sua morsettiera), GND in comune con la scheda.
// Movimento: mezzo passo (4096 passi a giro), rampa di accelerazione, bobine spente da fermo (non scalda, non consuma:
// il riduttore del 28BYJ-48 tiene la posizione). Passi generati da un timer (esp_timer), non dal loop.
// Posizione salvata in NVS a ogni arresto. Se manca la corrente durante un movimento la posizione diventa "incerta":
// con il finecorsa all'avvio il nodo torna allo 0 % da solo, altrimenti va ritarato.
// Taratura dalla pagina: muovi a passi fino al punto chiuso -> "qui è 0 %", poi fino al punto aperto -> "qui è 100 %".
// Tasto BOOT: pressione breve = va all'altro capo (o si ferma se si sta muovendo); 5 s = dimentica l'abbinamento.
#pragma once
#include <esp_timer.h>

#ifndef MOTOR_PINS
#define MOTOR_PINS 4, 5, 6, 7
#endif
#ifndef ENDSTOP_PIN
#define ENDSTOP_PIN -1
#endif
#define STEPS_PER_REV   4096      // 28BYJ-48 a mezzo passo (riduttore ~1:64)
#define SPEED_DEFAULT   600       // passi/s (~9 giri/min); oltre ~1000 il 28BYJ-48 perde passi
#define SPEED_MIN       50
#define SPEED_MAX       1000
#define SPEED_START     200       // partenza e arrivo della rampa
#define RAMP_STEPS      300       // passi per arrivare alla velocità piena
#define STATE_EVERY_MS  1000      // durante il movimento: uno STATE al secondo (avanzamento sulla pagina)

static const uint8_t motorPins[4] = {MOTOR_PINS};
static const uint8_t HALF_STEP[8] = {0b1000, 0b1100, 0b0100, 0b0110, 0b0010, 0b0011, 0b0001, 0b1001};

static volatile int32_t mPos = 0;        // passi dallo 0 % (verso logico, già corretto dall'inversione)
static volatile int32_t mTarget = 0;
static volatile bool    mRunning = false;
static volatile bool    mUnbounded = false;   // jog: si può andare oltre 0 % e 100 %
static int32_t  mTravel = STEPS_PER_REV;
static uint16_t mSpeed = SPEED_DEFAULT;
static bool     mReversed = false, mCalibrated = false, mUncertain = false;
static int32_t  mStartPos = 0;
static uint8_t  mPhase = 0;
static esp_timer_handle_t mTimer;
static bool     mWasRunning = false;
static uint32_t mLastState = 0;

static void coils(uint8_t bits) {
  for (int k = 0; k < 4; k++) digitalWrite(motorPins[k], (bits >> (3 - k)) & 1);
}

static bool endstopHit() {
#if ENDSTOP_PIN >= 0
  return digitalRead(ENDSTOP_PIN) == LOW;
#else
  return false;
#endif
}

// Un passo; poi riprogramma il timer per il successivo con la velocità della rampa
static void onStep(void*) {   // nel task di esp_timer (alta priorità)
  int32_t pos = mPos, target = mTarget;
  if (!mRunning || pos == target) { coils(0); mRunning = false; return; }
  int dir = target > pos ? 1 : -1;
  if (dir < 0 && endstopHit()) {          // arrivato sul finecorsa: questo è lo 0 %
    mPos = 0; mTarget = 0; coils(0); mRunning = false; return;
  }
  bool fwd = (dir > 0) != mReversed;
  mPhase = (mPhase + (fwd ? 1 : 7)) & 7;
  coils(HALF_STEP[mPhase]);
  mPos = pos + dir;
  int32_t done = abs(mPos - mStartPos), left = abs(target - mPos);
  int32_t ramp = min(done, left);
  uint32_t v = ramp >= RAMP_STEPS ? mSpeed : SPEED_START + (int32_t)(mSpeed - SPEED_START) * ramp / RAMP_STEPS;
  if (v < SPEED_MIN) v = SPEED_MIN;
  esp_timer_start_once(mTimer, 1000000UL / v);
}

static void motorGo(int32_t target, bool unbounded) {
  if (!unbounded) target = constrain(target, (int32_t)0, mTravel);
  mUnbounded = unbounded;
  mTarget = target;
  if (mRunning) return;                    // già in moto: il timer segue il nuovo obiettivo
  if (target == mPos) { stateDirty = true; return; }
  mStartPos = mPos;
  mRunning = true;
  prefs.putBool("moving", true);           // se manca la corrente adesso, all'avvio la posizione è incerta
  stateDirty = true;
  esp_timer_start_once(mTimer, 1000);
}

static void motorStop() {
  if (!mRunning) return;
  // si ferma dopo una breve frenata: obiettivo = posizione attuale + qualche passo nel verso del moto
  int32_t p = mPos;
  mTarget = mTarget > p ? p + min((int32_t)40, mTarget - p) : p - min((int32_t)40, p - mTarget);
}

static uint8_t pctOf(int32_t p) { return mTravel > 0 ? (uint8_t)constrain((p * 100 + mTravel / 2) / mTravel, 0, 100) : 0; }

static void saveCalib() {
  prefs.putInt("travel", mTravel);
  prefs.putUShort("speed", mSpeed);
  prefs.putBool("rev", mReversed);
  prefs.putBool("calib", mCalibrated);
}

static void hwBegin() {
  for (int k = 0; k < 4; k++) pinMode(motorPins[k], OUTPUT);
  coils(0);
#if ENDSTOP_PIN >= 0
  pinMode(ENDSTOP_PIN, INPUT_PULLUP);
#endif
  mTravel = prefs.getInt("travel", STEPS_PER_REV);
  mSpeed = constrain(prefs.getUShort("speed", SPEED_DEFAULT), SPEED_MIN, SPEED_MAX);
  mReversed = prefs.getBool("rev", false);
  mCalibrated = prefs.getBool("calib", false);
  mPos = prefs.getInt("pos", 0);
  mTarget = mPos;
  mUncertain = prefs.getBool("moving", false);
  esp_timer_create_args_t a = {};
  a.callback = onStep;
  a.name = "passi";
  esp_timer_create(&a, &mTimer);
#if ENDSTOP_PIN >= 0
  if (mUncertain) {                        // posizione persa: si torna sul finecorsa (al massimo 1,2 corse)
    Serial.println("Posizione incerta: torno sul finecorsa");
    mPos = mTravel + mTravel / 5;
    motorGo(-1, true);
    mUncertain = false;
  }
#endif
}

// Chiamata dal loop: arresto (salva la posizione) e avanzamento sulla pagina
static void hwPoll() {
  bool run = mRunning;
  if (run && millis() - mLastState >= STATE_EVERY_MS) { stateDirty = true; mLastState = millis(); }
  if (mWasRunning && !run) {
    coils(0);
    if (!mUnbounded) mPos = constrain(mPos, (int32_t)0, mTravel);
    prefs.putInt("pos", mPos);
    prefs.putBool("moving", false);
    stateDirty = true;
    Serial.printf("Fermo al %u %% (passo %d)\n", pctOf(mPos), (int)mPos);
  }
  if (!mWasRunning && run) mLastState = millis();
  mWasRunning = run;
}

static void printState() {
  Serial.printf("motore: %u %% (passo %d di %d), %s, velocità %u passi/s%s%s%s\n", pctOf(mPos), (int)mPos, (int)mTravel,
                mRunning ? (mTarget > mPos ? "apre" : "chiude") : "fermo", mSpeed, mCalibrated ? ", tarato" : ", NON tarato",
                mReversed ? ", verso invertito" : "", mUncertain ? ", POSIZIONE INCERTA" : "");
}

static void persistState() {}   // la posizione si salva all'arresto (hwPoll)

static void toggleMotor() {
  if (mRunning) motorStop();
  else motorGo(pctOf(mPos) < 50 ? mTravel : 0, false);
}

static uint8_t execCmd(const CmdPayload& c) {
  switch (c.code) {
    case CMD_SET: motorGo(c.value ? mTravel : 0, false); return ACK_OK;
    case CMD_TOGGLE: toggleMotor(); return ACK_OK;
    case CMD_MOVE:
      if (c.value > 100) return ACK_ERR_ARG;
      motorGo((int32_t)((int64_t)mTravel * c.value / 100), false);
      return ACK_OK;
    case CMD_STOP: motorStop(); return ACK_OK;
    case CMD_JOG: {
      int32_t d = (int32_t)c.value * 16;
      motorGo(mPos + (c.channel ? -d : d), true);
      return ACK_OK;
    }
    case CMD_CALIB:
      if (mRunning) return ACK_ERR_ARG;    // prima fermarsi
      switch (c.channel) {
        case CAL_ZERO: mPos = 0; mTarget = 0; mUncertain = false; break;
        case CAL_MAX: {
          int32_t p = mPos;
          if (abs(p) < 100) return ACK_ERR_ARG;   // troppo vicino allo 0 %
          if (p < 0) { mReversed = !mReversed; p = -p; }   // il 100 % è dall'altra parte: si inverte il verso
          mTravel = p; mPos = p; mTarget = p; mCalibrated = true; mUncertain = false;
          break;
        }
        case CAL_SPEED:
          if (c.value < SPEED_MIN / 10 || c.value > SPEED_MAX / 10) return ACK_ERR_ARG;
          mSpeed = c.value * 10;
          break;
        case CAL_RESET:
          mTravel = STEPS_PER_REV; mSpeed = SPEED_DEFAULT; mReversed = false; mCalibrated = false;
          mPos = 0; mTarget = 0;
          break;
        default: return ACK_ERR_ARG;
      }
      saveCalib();
      prefs.putInt("pos", mPos);
      prefs.putBool("moving", false);
      stateDirty = true;
      return ACK_OK;
    case CMD_GET: stateDirty = true; return ACK_OK;
  }
  return ACK_ERR_CMD;
}

static uint8_t buildState(uint8_t* out) {
  int32_t p = mPos, t = mTarget;
  bool run = mRunning;
  MotorState s;
  s.pct = pctOf(p);
  s.target = pctOf(t);
  s.moving = run ? (t > p ? 1 : 2) : 0;
  s.flags = (mCalibrated ? MF_CALIBRATED : 0) | (mUncertain ? MF_UNCERTAIN : 0) | (mReversed ? MF_REVERSED : 0) |
            (ENDSTOP_PIN >= 0 ? MF_ENDSTOP : 0);
  s.pos = p;
  s.travel = mTravel;
  s.speed = mSpeed;
  memcpy(out, &s, sizeof(s));
  return sizeof(s);
}

static void buttonShort() { toggleMotor(); }

// Console seriale: vai <0-100>, stop, passi <+-n>, zero, max
static bool consoleCmd(const char* cmd, const char* a1) {
  CmdPayload c = {};
  if (!strcmp(cmd, "vai") && a1) { c.code = CMD_MOVE; c.value = constrain(atoi(a1), 0, 100); }
  else if (!strcmp(cmd, "stop")) c.code = CMD_STOP;
  else if (!strcmp(cmd, "passi") && a1) {
    int n = atoi(a1);
    c.code = CMD_JOG; c.channel = n < 0; c.value = constrain(abs(n) / 16, 1, 255);
  } else if (!strcmp(cmd, "zero")) { c.code = CMD_CALIB; c.channel = CAL_ZERO; }
  else if (!strcmp(cmd, "max")) { c.code = CMD_CALIB; c.channel = CAL_MAX; }
  else return false;
  Serial.println(execCmd(c) == ACK_OK ? "ok" : "non eseguito");
  return true;
}
#define CONSOLE_HELP "comandi: stato, azzera, reset, vai <0-100>, stop, passi <+-n>, zero, max"

static const HelloPayload helloInfo = {NODE_MOTOR, 1, CAP_BUTTON, FW_VERSION};
static const char FW_ID[] = ENH_FW_ID("nodo", NODE_TYPE, 0);
