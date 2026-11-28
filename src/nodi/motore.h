// ESP-NOW Home — nodo motore (NODE_TYPE 7): motore passo-passo 28BYJ-48 5 V con driver ULN2003.
// Incluso da main.cpp: fornisce gli stessi agganci del nodo relè (hwBegin, execCmd, buildState, ...).
//
// Collegamenti (ESP32-C3 Super Mini o DevKitM-1), modificabili con build_flags:
//   MOTOR_PINS        IN1, IN2, IN3, IN4 del driver ULN2003           (predefinito 4, 5, 6, 7)
//   END_CLOSED_PIN    finecorsa sulla posizione chiusa (0 %), verso GND  (predefinito 3)
//   END_OPEN_PIN      finecorsa sulla posizione aperta (100 %), verso GND (predefinito 10)
//   Il driver va alimentato a 5 V (+ e − della sua morsettiera), GND in comune con la scheda.
//   Finecorsa: microswitch "normalmente aperto" (si chiude quando il meccanismo lo preme), pull-up interno.
//
// Finecorsa: si scelgono dalla pagina (Modifica -> Taratura), non servono per forza:
//   nessuno       taratura a software (come prima): "qui è chiuso" / "qui è aperto"
//   solo chiuso   andando allo 0 % il motore prosegue finché non tocca lo switch: lì è lo 0 % (si ritrova la posizione
//                 anche dopo un blackout); la corsa resta quella tarata
//   tutti e due   in più va fino allo switch dell'aperto e c'è la taratura automatica (chiuso -> aperto, misura la corsa)
//   Uso normale: alla velocità scelta fino a 300 passi prima della fine nota, poi accostamento lento (200 passi/s)
//   fino allo switch. Taratura automatica e ricerca dopo un blackout: sempre lente (250 passi/s).
//   Se lo switch non arriva entro un margine (1/5 della corsa, almeno 400 passi) la posizione diventa "incerta".
//   Lo stato degli switch si vede sulla pagina anche quando non sono in uso: serve per provare i collegamenti.
// Movimento: mezzo passo (4096 passi a giro), rampa di accelerazione, bobine spente da fermo (non scalda, non consuma:
// il riduttore del 28BYJ-48 tiene la posizione). Passi generati da un timer (esp_timer), non dal loop.
// Posizione salvata in NVS a ogni arresto. Se manca la corrente durante un movimento la posizione diventa "incerta":
// con il finecorsa del chiuso all'avvio il nodo ci torna da solo, altrimenti va ritarato.
// Tasto BOOT: pressione breve = va all'altro capo (o si ferma se si sta muovendo); 5 s = dimentica l'abbinamento.
#pragma once
#include <esp_timer.h>

#ifndef MOTOR_PINS
#define MOTOR_PINS 4, 5, 6, 7
#endif
#ifndef END_CLOSED_PIN
#if defined(ENDSTOP_PIN) && ENDSTOP_PIN >= 0   // nome vecchio
#define END_CLOSED_PIN ENDSTOP_PIN
#else
#define END_CLOSED_PIN 3
#endif
#endif
#ifndef END_OPEN_PIN
#define END_OPEN_PIN 10
#endif
#define STEPS_PER_REV   4096      // 28BYJ-48 a mezzo passo (riduttore ~1:64)
#define SPEED_DEFAULT   600       // passi/s (~9 giri/min); oltre ~1000 il 28BYJ-48 perde passi
#define SPEED_MIN       50
#define SPEED_MAX       1000
#define SPEED_START     200       // partenza e arrivo (sotto ~150 passi/s il 28BYJ-48 vibra)
#define ACCEL           500.0f    // accelerazione costante, passi/s² (da 200 a 600 passi/s in ~320 passi, 0,8 s)
#define SEEK_MAX        (STEPS_PER_REV * 50)   // ricerca di uno switch senza corsa nota: al massimo 50 giri (■ la ferma)
#define SPEED_LEARN     250       // ricerca lenta degli switch (taratura automatica, posizione persa)
#define SPEED_APPROACH  SPEED_START   // accostamento allo switch: stessa velocità di arrivo, si raccorda senza scalini
#define APPROACH_STEPS  300       // l'accostamento lento inizia a questa distanza dalla fine nota
#define STATE_EVERY_MS  2000      // durante il movimento: uno STATE ogni 2 s (pochi messaggi radio: passi più regolari)

enum : uint8_t { END_CLOSED = 1, END_OPEN = 2 };
enum : uint8_t { SEEK_NONE = 0, SEEK_CLOSED = 1, SEEK_OPEN = 2 };

static const uint8_t motorPins[4] = {MOTOR_PINS};
static const uint8_t HALF_STEP[8] = {0b1000, 0b1100, 0b0100, 0b0110, 0b0010, 0b0011, 0b0001, 0b1001};

static volatile int32_t mPos = 0;        // passi dallo 0 % (verso logico, già corretto dall'inversione)
static volatile int32_t mTarget = 0;
static volatile bool    mRunning = false;
static volatile bool    mUnbounded = false;   // jog e ricerca degli switch: si può andare oltre 0 % e 100 %
static volatile uint8_t mSeek = SEEK_NONE;    // si sta cercando uno switch
static volatile bool    mHit = false;         // lo switch cercato è stato toccato
static volatile bool    mSlowSeek = false;    // ricerca lenta (posizione dello switch sconosciuta)
static int32_t  mTravel = STEPS_PER_REV;
static uint16_t mSpeed = SPEED_DEFAULT;
static uint8_t  mEnds = 0;                    // finecorsa in uso (END_CLOSED | END_OPEN)
static uint8_t  mAuto = 0;                    // taratura automatica: 1 = verso il chiuso, 2 = verso l'aperto,
                                              // 3 = solo ricerca dello 0 % (c'è solo il finecorsa del chiuso)
static bool     mReversed = false, mCalibrated = false, mUncertain = false, mUserStop = false;
static int32_t  mStartPos = 0;
static uint8_t  mPhase = 0;
static esp_timer_handle_t mTimer;
static bool     mWasRunning = false;
static uint32_t mLastState = 0;
static uint8_t  mLastSw = 0;

static void coils(uint8_t bits) {
  for (int k = 0; k < 4; k++) digitalWrite(motorPins[k], (bits >> (3 - k)) & 1);
}

static bool swClosed() { return digitalRead(END_CLOSED_PIN) == LOW; }
static bool swOpen() { return digitalRead(END_OPEN_PIN) == LOW; }

// Accelerazione costante (come AccelStepper): a `dist` passi dal punto di partenza/arrivo la velocità è
// sqrt(lo² + 2·ACCEL·dist), al massimo hi. Sale e scende in modo continuo, senza indugi agli estremi.
static uint32_t rampSpeed(int32_t dist, uint32_t lo, uint32_t hi) {
  if (hi <= lo) return hi;
  float v = sqrtf((float)lo * lo + 2 * ACCEL * (dist > 0 ? dist : 0));
  return v >= hi ? hi : (uint32_t)v;
}
static volatile uint32_t mCurV = 0;      // velocità del passo appena fatto (per la frenata)

// Un passo; poi riprogramma il timer per il successivo con la velocità della rampa
static void onStep(void*) {   // nel task di esp_timer (alta priorità)
  int32_t pos = mPos, target = mTarget;
  if (!mRunning || pos == target) { coils(0); mRunning = false; return; }
  int dir = target > pos ? 1 : -1;
  if (dir < 0 && (mEnds & END_CLOSED) && swClosed()) {       // switch del chiuso: questo è lo 0 %
    mPos = 0; mTarget = 0;
    if (mSeek == SEEK_CLOSED) mHit = true;
    coils(0); mRunning = false; return;
  }
  if (dir > 0 && (mEnds & END_OPEN) && swOpen()) {           // switch dell'aperto
    if (mSeek == SEEK_OPEN) mHit = true;
    if (mAuto != 2) mPos = mTravel;                          // nella taratura automatica la posizione è la corsa
    mTarget = mPos;
    coils(0); mRunning = false; return;
  }
  bool fwd = (dir > 0) != mReversed;
  mPhase = (mPhase + (fwd ? 1 : 7)) & 7;
  coils(HALF_STEP[mPhase]);
  mPos = pos + dir;
  int32_t p = mPos, done = abs(p - mStartPos);
  uint32_t v;
  if (mSeek == SEEK_NONE) {                // normale: accelera, viaggia, frena sull'obiettivo
    v = min(rampSpeed(done, SPEED_START, mSpeed), rampSpeed(abs(target - p), SPEED_START, mSpeed));
  } else if (mSlowSeek) {                  // ricerca lenta: piano e costante fino allo switch
    v = rampSpeed(done, SPEED_START, min((uint32_t)mSpeed, (uint32_t)SPEED_LEARN));
  } else {                                 // accostamento: veloce fino a poco prima della fine nota, poi piano
    int32_t toZone = (mSeek == SEEK_CLOSED ? p : mTravel - p) - APPROACH_STEPS;
    v = toZone <= 0 ? SPEED_APPROACH
                    : min(rampSpeed(done, SPEED_START, mSpeed), rampSpeed(toZone, SPEED_APPROACH, mSpeed));
  }
  if (v < SPEED_MIN) v = SPEED_MIN;
  mCurV = v;
  esp_timer_start_once(mTimer, 1000000UL / v);
}

static void motorRun(int32_t target, bool unbounded) {
  mUnbounded = unbounded;
  mTarget = target;
  mUserStop = false;
  if (mRunning) return;                    // già in moto: il timer segue il nuovo obiettivo
  if (target == mPos) { mSeek = SEEK_NONE; stateDirty = true; return; }
  mStartPos = mPos;
  mRunning = true;
  prefs.putBool("moving", true);           // se manca la corrente adesso, all'avvio la posizione è incerta
  stateDirty = true;
  esp_timer_start_once(mTimer, 1000);
}

// Cerca uno switch: prosegue fino a toccarlo, al massimo per `limit` passi
static void seek(uint8_t which, int32_t limit, bool slow) {
  mSeek = which;
  mHit = false;
  mSlowSeek = slow;
  motorRun(which == SEEK_CLOSED ? mPos - limit : mPos + limit, true);
}

static int32_t seekMargin() { return max((int32_t)400, mTravel / 5); }

// Va a una posizione; agli estremi, con il finecorsa in uso, prosegue fino allo switch
static void motorGo(int32_t target) {
  target = constrain(target, (int32_t)0, mTravel);
  mAuto = 0;
  if (target == 0 && (mEnds & END_CLOSED)) seek(SEEK_CLOSED, mPos + seekMargin(), false);
  else if (target == mTravel && (mEnds & END_OPEN)) seek(SEEK_OPEN, mTravel - mPos + seekMargin(), false);
  else { mSeek = SEEK_NONE; motorRun(target, false); }
}

static void motorStop() {
  if (!mRunning) return;
  mUserStop = true;
  mAuto = 0;
  if (mSeek) { mSeek = SEEK_NONE; mUnbounded = false; }   // frena con la rampa normale, poi dentro 0-100 %
  // frenata con la stessa accelerazione: spazio = (v² - v0²) / 2a dalla velocità attuale
  float v = mCurV;
  int32_t p = mPos, brake = v > SPEED_START ? (int32_t)((v * v - (float)SPEED_START * SPEED_START) / (2 * ACCEL)) + 1 : 1;
  mTarget = mTarget > p ? p + min(brake, mTarget - p) : p - min(brake, p - mTarget);
}

static uint8_t pctOf(int32_t p) { return mTravel > 0 ? (uint8_t)constrain((p * 100 + mTravel / 2) / mTravel, 0, 100) : 0; }

static void saveCalib() {
  prefs.putInt("travel", mTravel);
  prefs.putUShort("speed", mSpeed);
  prefs.putBool("rev", mReversed);
  prefs.putBool("calib", mCalibrated);
  prefs.putUChar("ends", mEnds);
}

static uint8_t switches() { return (swClosed() ? END_CLOSED : 0) | (swOpen() ? END_OPEN : 0); }

static void hwBegin() {
  for (int k = 0; k < 4; k++) pinMode(motorPins[k], OUTPUT);
  coils(0);
  pinMode(END_CLOSED_PIN, INPUT_PULLUP);
  pinMode(END_OPEN_PIN, INPUT_PULLUP);
  mTravel = prefs.getInt("travel", STEPS_PER_REV);
  mSpeed = constrain(prefs.getUShort("speed", SPEED_DEFAULT), SPEED_MIN, SPEED_MAX);
  mReversed = prefs.getBool("rev", false);
  mCalibrated = prefs.getBool("calib", false);
#if defined(ENDSTOP_PIN) && ENDSTOP_PIN >= 0
  mEnds = prefs.getUChar("ends", END_CLOSED);   // compilato con il vecchio -DENDSTOP_PIN: finecorsa del chiuso in uso
#else
  mEnds = prefs.getUChar("ends", 0);
#endif
  mPos = prefs.getInt("pos", 0);
  mTarget = mPos;
  mUncertain = prefs.getBool("moving", false);
  mLastSw = switches();
  esp_timer_create_args_t a = {};
  a.callback = onStep;
  a.name = "passi";
  esp_timer_create(&a, &mTimer);
  if (mUncertain && (mEnds & END_CLOSED)) {   // posizione persa: si torna sullo switch del chiuso
    Serial.println("Posizione incerta: torno piano sul finecorsa del chiuso");
    seek(SEEK_CLOSED, SEEK_MAX, true);
  }
}

// Chiamata dal loop: arresto (salva la posizione), taratura automatica, switch, avanzamento sulla pagina
static void hwPoll() {
  bool run = mRunning;
  if (run && millis() - mLastState >= STATE_EVERY_MS) { stateDirty = true; mLastState = millis(); }
  uint8_t sw = switches();
  if (sw != mLastSw) { mLastSw = sw; stateDirty = true; }   // la pagina mostra gli switch premuti
  if (mWasRunning && !run) {
    coils(0);
    uint8_t s = mSeek;
    mSeek = SEEK_NONE;
    if (s && mHit) {
      mUncertain = false;
      if (mAuto == 3) {                    // solo lo zero: fatto
        mAuto = 0;
        Serial.println("Zero trovato sul finecorsa del chiuso");
      } else if (mAuto == 1) {             // taratura automatica: sul chiuso, ora verso l'aperto
        mAuto = 2;
        Serial.println("Taratura automatica: chiuso trovato, vado verso l'aperto");
        mWasRunning = false;
        seek(SEEK_OPEN, SEEK_MAX, true);
        return;
      }
      if (mAuto == 2) {                    // sull'aperto: la posizione è la corsa
        mAuto = 0;
        if (mPos >= 100) { mTravel = mPos; mCalibrated = true; saveCalib(); }
        Serial.printf("Taratura automatica finita: corsa %d passi\n", (int)mTravel);
      }
    } else if (s && !mUserStop) {          // lo switch non è arrivato
      mUncertain = true;
      mAuto = 0;
      Serial.println("Finecorsa non trovato: posizione incerta (controlla lo switch o ritara)");
    } else {
      mAuto = 0;
    }
    if (!mUnbounded || s) mPos = constrain(mPos, (int32_t)0, mTravel);
    mTarget = mPos;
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
  Serial.printf("finecorsa in uso: %s; switch chiuso (GPIO%d) %s, aperto (GPIO%d) %s\n",
                mEnds == 3 ? "chiuso e aperto" : mEnds == 1 ? "solo chiuso" : mEnds == 2 ? "solo aperto" : "nessuno",
                END_CLOSED_PIN, swClosed() ? "PREMUTO" : "libero", END_OPEN_PIN, swOpen() ? "PREMUTO" : "libero");
}

static void persistState() {}   // la posizione si salva all'arresto (hwPoll)

static void toggleMotor() {
  if (mRunning) motorStop();
  else motorGo(pctOf(mPos) < 50 ? mTravel : 0);
}

static uint8_t execCmd(const CmdPayload& c) {
  switch (c.code) {
    case CMD_SET: motorGo(c.value ? mTravel : 0); return ACK_OK;
    case CMD_TOGGLE: toggleMotor(); return ACK_OK;
    case CMD_MOVE:
      if (c.value > 100) return ACK_ERR_ARG;
      motorGo((int32_t)((int64_t)mTravel * c.value / 100));
      return ACK_OK;
    case CMD_STOP: motorStop(); return ACK_OK;
    case CMD_JOG: {
      int32_t d = (int32_t)c.value * ((c.channel & 2) ? 1024 : 16);
      mAuto = 0;
      mSeek = SEEK_NONE;
      int32_t from = mRunning ? mTarget : mPos;   // pressioni ripetute si sommano
      motorRun(from + ((c.channel & 1) ? -d : d), true);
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
          mTravel = STEPS_PER_REV; mSpeed = SPEED_DEFAULT; mReversed = false; mCalibrated = false; mEnds = 0;
          mPos = 0; mTarget = 0;
          break;
        case CAL_ENDS:
          if (c.value > 3) return ACK_ERR_ARG;
          mEnds = c.value;
          break;
        case CAL_REVERSE:
          mReversed = !mReversed;
          break;
        case CAL_AUTO:   // con i due switch: zero e corsa; con il solo switch del chiuso: solo lo zero
          if (!(mEnds & END_CLOSED)) return ACK_ERR_ARG;
          mAuto = (mEnds & END_OPEN) ? 1 : 3;
          Serial.println("Taratura automatica: cerco piano il finecorsa del chiuso");
          seek(SEEK_CLOSED, SEEK_MAX, true);
          stateDirty = true;
          return ACK_OK;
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
  s.target = mSeek == SEEK_CLOSED ? 0 : mSeek == SEEK_OPEN ? 100 : pctOf(t);
  s.moving = run ? (t > p ? 1 : 2) : 0;
  uint8_t sw = switches();
  s.flags = (mCalibrated ? MF_CALIBRATED : 0) | (mUncertain ? MF_UNCERTAIN : 0) | (mReversed ? MF_REVERSED : 0) |
            ((mEnds & END_CLOSED) ? MF_ENDSTOP : 0) | ((mEnds & END_OPEN) ? MF_END_OPEN : 0) |
            ((sw & END_CLOSED) ? MF_AT_CLOSED : 0) | ((sw & END_OPEN) ? MF_AT_OPEN : 0) | (mAuto ? MF_AUTOCAL : 0);
  s.pos = p;
  s.travel = mTravel;
  s.speed = mSpeed;
  memcpy(out, &s, sizeof(s));
  return sizeof(s);
}

static void buttonShort() { toggleMotor(); }

// Console seriale: vai <0-100>, stop, passi <+-n>, zero, max, finecorsa <0-3>, inverti, autotaratura
static bool consoleCmd(const char* cmd, const char* a1) {
  CmdPayload c = {};
  if (!strcmp(cmd, "vai") && a1) { c.code = CMD_MOVE; c.value = constrain(atoi(a1), 0, 100); }
  else if (!strcmp(cmd, "stop")) c.code = CMD_STOP;
  else if (!strcmp(cmd, "passi") && a1) {
    long n = atol(a1), a = labs(n);
    c.code = CMD_JOG;
    c.channel = (n < 0 ? 1 : 0) | (a > 255 * 16 ? 2 : 0);
    c.value = constrain(a > 255 * 16 ? (a + 512) / 1024 : a / 16, 1L, 255L);
  } else if (!strcmp(cmd, "zero")) { c.code = CMD_CALIB; c.channel = CAL_ZERO; }
  else if (!strcmp(cmd, "max")) { c.code = CMD_CALIB; c.channel = CAL_MAX; }
  else if (!strcmp(cmd, "finecorsa") && a1) { c.code = CMD_CALIB; c.channel = CAL_ENDS; c.value = atoi(a1); }
  else if (!strcmp(cmd, "inverti")) { c.code = CMD_CALIB; c.channel = CAL_REVERSE; }
  else if (!strcmp(cmd, "autotaratura")) { c.code = CMD_CALIB; c.channel = CAL_AUTO; }
  else return false;
  Serial.println(execCmd(c) == ACK_OK ? "ok" : "non eseguito");
  return true;
}
#define CONSOLE_HELP "comandi: stato, azzera, reset, vai <0-100>, stop, passi <+-n>, zero, max, finecorsa <0-3>, inverti, autotaratura"

static const HelloPayload helloInfo = {NODE_MOTOR, 1, CAP_BUTTON, FW_VERSION};
static const char FW_ID[] = ENH_FW_ID("nodo", NODE_TYPE, 0);
