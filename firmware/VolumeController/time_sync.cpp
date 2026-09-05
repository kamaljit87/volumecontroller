// Wall-clock helper. USB CDC accepts the connected computer's local
// time (HID cannot read it). Swipe adjustments and compile stamps are
// fallbacks. Optional NTP replaces them if WIFI_SSID is set.

#include <string.h>
#include <Preferences.h>
#include <WiFi.h>
#include "time_sync.h"
#include "build_time.h"
#include "config.h"
#include "debug.h"

static time_t baseEpoch = 0;
static uint32_t baseMs = 0;
static bool ntpOk = false;
static bool wifiStarted = false;
static uint32_t lastNtpTry = 0;
static uint32_t lastSaveMs = 0;
static bool hostDirty = false;
static char lineBuf[40];
static uint8_t lineLen = 0;
static Preferences prefs;

static int monthIndex(const char *mon) {
  static const char *names = "JanFebMarAprMayJunJulAugSepOctNovDec";
  for (int i = 0; i < 12; i++) {
    if (strncmp(mon, names + i * 3, 3) == 0) return i;
  }
  return 0;
}

static time_t parseStamp(const char *date, const char *tod) {
  struct tm t;
  memset(&t, 0, sizeof(t));
  char mon[4] = {0};
  int day = 1, year = 2026, h = 0, mi = 0, s = 0;
  sscanf(date, "%3s %d %d", mon, &day, &year);
  sscanf(tod, "%d:%d:%d", &h, &mi, &s);
  t.tm_year = year - 1900;
  t.tm_mon = monthIndex(mon);
  t.tm_mday = day;
  t.tm_hour = h;
  t.tm_min = mi;
  t.tm_sec = s;
  t.tm_isdst = 0;
  return mktime(&t);
}

static time_t currentEpoch() {
  if (ntpOk) return time(nullptr);
  return baseEpoch + (time_t)((millis() - baseMs) / 1000);
}

static void saveEpoch() {
  if (ntpOk) return;
  prefs.putLong("epoch", (long)currentEpoch());
}

static bool applyLocal(int year, int mon, int day, int h, int mi, int s) {
  if (year < 2024 || year > 2099) return false;
  if (mon < 1 || mon > 12) return false;
  if (day < 1 || day > 31) return false;
  if (h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60) return false;

  struct tm t;
  memset(&t, 0, sizeof(t));
  t.tm_year = year - 1900;
  t.tm_mon = mon - 1;
  t.tm_mday = day;
  t.tm_hour = h;
  t.tm_min = mi;
  t.tm_sec = s;
  t.tm_isdst = 0;
  const time_t epoch = mktime(&t);
  if (epoch == (time_t)-1) return false;

  baseEpoch = epoch;
  baseMs = millis();
  ntpOk = false;
  hostDirty = true;
  saveEpoch();
  DBG_PRINT("[TIME] host %04d-%02d-%02d %02d:%02d:%02d\n",
            year, mon, day, h, mi, s);
  return true;
}

static void handleHostLine(char *line) {
  if (line[0] == 'l') line[0] = 'L';
  int year, mon, day, h, mi, s;
  if (sscanf(line, "L%d-%d-%d %d:%d:%d",
             &year, &mon, &day, &h, &mi, &s) == 6) {
    applyLocal(year, mon, day, h, mi, s);
    return;
  }
  if (sscanf(line, "TIME %d-%d-%d %d:%d:%d",
             &year, &mon, &day, &h, &mi, &s) == 6) {
    applyLocal(year, mon, day, h, mi, s);
  }
}

bool timeSyncApplyHostLine(const char *line) {
  if (!line || !line[0]) return false;
  char buf[40];
  strncpy(buf, line, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = 0;
  for (char *p = buf; *p; p++) {
    if (*p == '\r' || *p == '\n') {
      *p = 0;
      break;
    }
  }
  handleHostLine(buf);
  return true;
}

static void pollHostSerial() {
  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      lineBuf[lineLen] = 0;
      if (lineLen > 0) handleHostLine(lineBuf);
      lineLen = 0;
      continue;
    }
    if (lineLen < sizeof(lineBuf) - 1) lineBuf[lineLen++] = c;
    else lineLen = 0;
  }
}

void timeSyncBegin() {
  prefs.begin("vc_time", false);
  baseEpoch = parseStamp(BUILD_DATE, BUILD_TIME);
  const time_t saved = (time_t)prefs.getLong("epoch", 0);
  if (saved > baseEpoch) baseEpoch = saved;
  baseMs = millis();
  ntpOk = false;
  lineLen = 0;
  hostDirty = false;

  DBG_PRINT("[TIME] start %s %s\n", BUILD_DATE, BUILD_TIME);

  if (WIFI_SSID[0] == 0) return;

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  wifiStarted = true;
  configTime(NTP_OFFSET_SEC, 0, "pool.ntp.org", "time.google.com");
  DBG_PRINT("[TIME] WiFi + NTP starting (%s)\n", WIFI_SSID);
}

void timeSyncTick() {
  pollHostSerial();

  if (!ntpOk && (millis() - lastSaveMs) >= 60000) {
    lastSaveMs = millis();
    saveEpoch();
  }

  if (!wifiStarted || ntpOk) return;
  if (millis() - lastNtpTry < 1000) return;
  lastNtpTry = millis();

  if (WiFi.status() != WL_CONNECTED) return;

  struct tm t;
  if (getLocalTime(&t, 20) && t.tm_year >= (2024 - 1900)) {
    ntpOk = true;
    DBG_PRINT("[TIME] NTP %02d:%02d:%02d\n", t.tm_hour, t.tm_min, t.tm_sec);
  }
}

void timeSyncNow(struct tm *out) {
  if (!out) return;
  time_t now = currentEpoch();
  localtime_r(&now, out);
}

void timeSyncAdjust(int32_t deltaSec) {
  if (deltaSec == 0 || ntpOk) return;
  baseEpoch += (time_t)deltaSec;
  saveEpoch();
}

bool timeSyncFromNetwork() {
  return ntpOk;
}

bool timeSyncConsumeHostUpdate() {
  const bool dirty = hostDirty;
  hostDirty = false;
  return dirty;
}
