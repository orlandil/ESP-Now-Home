#include "casa.h"
#include "meteo.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include <math.h>

static Preferences cprefs;
static char label[32] = "";
static float lat = NAN, lon = NAN;
static bool ntpStarted = false;
static int sunDay = -1;            // giorno dell'anno dei valori calcolati
static int sunrise = -1, sunset = -1;

void uiCasa();                     // in web.cpp

bool casaHaPosizione() { return !isnan(lat) && !isnan(lon); }
bool casaPosizione(float& la, float& lo) {
  la = lat;
  lo = lon;
  return casaHaPosizione();
}

bool casaOraValida() {
  time_t now = time(nullptr);
  return now > 1735689600;  // dopo il 1/1/2025: l'NTP ha risposto
}

static bool localNow(struct tm& t) {
  if (!casaOraValida()) return false;
  time_t now = time(nullptr);
  localtime_r(&now, &t);
  return true;
}

int casaMinuti() {
  struct tm t;
  return localNow(t) ? t.tm_hour * 60 + t.tm_min : -1;
}

// ============================================================
// Alba e tramonto (Almanac for Computers, 1990)
// ============================================================
static const double D2R = M_PI / 180.0, R2D = 180.0 / M_PI;

static double norm(double v, double max) {
  v = fmod(v, max);
  return v < 0 ? v + max : v;
}

// Minuti dalla mezzanotte locale; -1 = il sole non sorge / non tramonta quel giorno
static int sunEvent(int dayOfYear, bool rise, double latDeg, double lonDeg, double utcOffsetH) {
  double lngHour = lonDeg / 15.0;
  double t = dayOfYear + ((rise ? 6.0 : 18.0) - lngHour) / 24.0;
  double M = 0.9856 * t - 3.289;
  double L = norm(M + 1.916 * sin(M * D2R) + 0.020 * sin(2 * M * D2R) + 282.634, 360.0);
  double RA = norm(R2D * atan(0.91764 * tan(L * D2R)), 360.0);
  RA += floor(L / 90.0) * 90.0 - floor(RA / 90.0) * 90.0;  // stesso quadrante di L
  RA /= 15.0;
  double sinDec = 0.39782 * sin(L * D2R);
  double cosDec = cos(asin(sinDec));
  double cosH = (cos(90.833 * D2R) - sinDec * sin(latDeg * D2R)) / (cosDec * cos(latDeg * D2R));
  if (cosH > 1 || cosH < -1) return -1;
  double H = rise ? 360.0 - R2D * acos(cosH) : R2D * acos(cosH);
  H /= 15.0;
  double T = H + RA - 0.06571 * t - 6.622;
  double local = norm(T - lngHour + utcOffsetH, 24.0);
  return (int)lround(local * 60.0) % 1440;
}

static void computeSun(bool force) {
  struct tm t;
  if (!localNow(t) || !casaHaPosizione()) {
    sunrise = sunset = -1;
    return;
  }
  if (!force && t.tm_yday == sunDay) return;
  sunDay = t.tm_yday;
  double offset = t.tm_isdst > 0 ? 2.0 : 1.0;  // fuso italiano (CASA_TZ)
  sunrise = sunEvent(t.tm_yday + 1, true, lat, lon, offset);
  sunset = sunEvent(t.tm_yday + 1, false, lat, lon, offset);
  Serial.printf("Oggi a %s: alba %02d:%02d, tramonto %02d:%02d\n", label, sunrise / 60, sunrise % 60,
                sunset / 60, sunset % 60);
  uiCasa();
}

int casaAlba() { return sunrise; }
int casaTramonto() { return sunset; }

// ============================================================
void casaBegin() {
  setenv("TZ", CASA_TZ, 1);
  tzset();
  cprefs.begin("casa", false);
  cprefs.getString("label", label, sizeof(label));
  lat = cprefs.getFloat("lat", NAN);
  lon = cprefs.getFloat("lon", NAN);
}

bool casaSetPosizione(const char* l, float la, float lo) {
  if (isnan(la) || isnan(lo) || la < -66 || la > 66 || lo < -180 || lo > 180) return false;
  strlcpy(label, l && *l ? l : "casa", sizeof(label));
  lat = la;
  lon = lo;
  cprefs.putString("label", label);
  cprefs.putFloat("lat", lat);
  cprefs.putFloat("lon", lon);
  computeSun(true);
  uiCasa();
  meteoAggiorna();  // previsioni per il posto nuovo
  return true;
}

void casaPoll() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  if (!ntpStarted && WiFi.status() == WL_CONNECTED) {
    configTzTime(CASA_TZ, "pool.ntp.org", "time.inrim.it", "time.google.com");
    ntpStarted = true;
  }
  static bool wasValid = false;
  bool valid = casaOraValida();
  if (valid && !wasValid) {
    struct tm t;
    localNow(t);
    Serial.printf("Ora sincronizzata: %02d/%02d/%04d %02d:%02d\n", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900,
                  t.tm_hour, t.tm_min);
    computeSun(true);
    uiCasa();
  }
  wasValid = valid;
  computeSun(false);  // cambio di giorno
}

static String hhmm(int m) {
  if (m < 0) return "";
  char b[6];
  snprintf(b, sizeof(b), "%02d:%02d", m / 60, m % 60);
  return b;
}

void casaJson(JsonObject o) {
  o["label"] = label;
  if (casaHaPosizione()) {
    o["lat"] = serialized(String(lat, 4));
    o["lon"] = serialized(String(lon, 4));
  }
  o["timeOk"] = casaOraValida();
  if (casaOraValida()) o["now"] = (uint32_t)time(nullptr);
  if (sunrise >= 0) o["sunrise"] = hhmm(sunrise);
  if (sunset >= 0) o["sunset"] = hhmm(sunset);
}

void casaPrint() {
  struct tm t;
  if (localNow(t))
    Serial.printf("Ora: %02d/%02d/%04d %02d:%02d:%02d%s\n", t.tm_mday, t.tm_mon + 1, t.tm_year + 1900, t.tm_hour,
                  t.tm_min, t.tm_sec, t.tm_isdst > 0 ? " (ora legale)" : "");
  else
    Serial.println("Ora: non ancora sincronizzata (serve il WiFi di casa)");
  if (casaHaPosizione())
    Serial.printf("Posizione: %s (%.4f, %.4f); alba %s, tramonto %s\n", label, lat, lon, hhmm(sunrise).c_str(),
                  hhmm(sunset).c_str());
  else
    Serial.println("Posizione: non impostata (pagina web -> Impostazioni -> Generali -> Casa)");
}
