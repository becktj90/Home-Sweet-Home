// ============================================================================
//  Home Sweet Home
//  Daily solar/home energy text-message report, running on an
//  Adafruit Feather HUZZAH ESP8266.
//
//  What it does:
//    * Joins your home WiFi and syncs the clock over the internet (NTP).
//    * Every minute, reads running energy totals from your Tesla Powerwall
//      Gateway (or SPAN panel) over the LAN.
//    * Works out today's true sunset time from your lat/long (no API needed).
//    * At sunset it computes how much energy flowed since local midnight and
//      texts you a tidy summary via Twilio.
//
//  It is a "gateway" in the sense that it sits on your WiFi, talks to the
//  Powerwall/SPAN locally, and reaches out to Twilio to send the SMS.
//
//  Board:   Adafruit Feather HUZZAH ESP8266
//  Needs:   ESP8266 board package + ArduinoJson (Library Manager)
//  See README.md for the full setup walk-through.
// ============================================================================

#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP8266HTTPClient.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <base64.h>
#include <time.h>
#include <math.h>
#include "config.h"

// ---------------------------------------------------------------------------
//  Data model
// ---------------------------------------------------------------------------
// Lifetime, ever-increasing Watt-hour counters read from the meter. We take
// the difference between "now" and "the value at local midnight" to get the
// energy for the day.
struct Totals {
  double solarWh          = 0;  // energy the solar produced
  double homeWh           = 0;  // energy the home consumed
  double gridImportWh     = 0;  // energy bought from the grid
  double gridExportWh     = 0;  // energy sold back to the grid
  double battChargeWh     = 0;  // energy stored into the battery
  double battDischargeWh  = 0;  // energy pulled from the battery
  double solarInstantW    = 0;  // instantaneous solar power right now
  double batterySocPct    = -1; // battery state of charge (%), -1 if unknown
  bool   valid            = false;
};

// Baseline captured at local midnight, persisted so a reboot doesn't lose the
// day's accumulation.
struct DayState {
  char   date[11]     = "";     // "YYYY-MM-DD"
  Totals baseline;
  bool   sentToday    = false;
};

DayState day;
const char* STATE_FILE = "/day.json";
unsigned long lastPollMs = 0;

// ---------------------------------------------------------------------------
//  Small helpers
// ---------------------------------------------------------------------------
String urlEncode(const String& s) {
  String out;
  const char* hex = "0123456789ABCDEF";
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += c;
    } else {
      out += '%';
      out += hex[(c >> 4) & 0xF];
      out += hex[c & 0xF];
    }
  }
  return out;
}

// Current UTC offset in seconds for the active timezone (DST-aware).
long currentUtcOffsetSec() {
  time_t now = time(nullptr);
  struct tm lt, gt;
  localtime_r(&now, &lt);
  gmtime_r(&now, &gt);
  // mktime() interprets a struct tm as *local* time. Feeding it the UTC
  // breakdown yields a value shifted by exactly the offset.
  return (long)(mktime(&lt) - mktime(&gt));
}

// ---------------------------------------------------------------------------
//  Sunset: NOAA solar-position equations. Returns local minutes-after-midnight
//  for sunset, or -1 if the sun doesn't set that day (extreme latitudes).
// ---------------------------------------------------------------------------
int sunsetLocalMinutes(int dayOfYear, double lat, double lng, double tzHours) {
  double gamma = 2.0 * PI / 365.0 * (dayOfYear - 1);
  double eqtime = 229.18 * (0.000075
                  + 0.001868 * cos(gamma)     - 0.032077 * sin(gamma)
                  - 0.014615 * cos(2 * gamma) - 0.040849 * sin(2 * gamma));
  double decl = 0.006918
              - 0.399912 * cos(gamma)     + 0.070257 * sin(gamma)
              - 0.006758 * cos(2 * gamma) + 0.000907 * sin(2 * gamma)
              - 0.002697 * cos(3 * gamma) + 0.001480 * sin(3 * gamma);

  double latRad = lat * DEG_TO_RAD;
  double cosZen = cos(90.833 * DEG_TO_RAD);   // 90.833 = geometric + refraction
  double cosH = cosZen / (cos(latRad) * cos(decl)) - tan(latRad) * tan(decl);
  if (cosH < -1.0 || cosH > 1.0) return -1;   // no sunrise/sunset today

  double haDeg = acos(cosH) * RAD_TO_DEG;
  // Sunset in UTC minutes: solar noon + hour-angle time.
  double sunsetUtcMin = 720.0 - 4.0 * (lng - haDeg) - eqtime;
  double localMin = sunsetUtcMin + tzHours * 60.0;
  while (localMin < 0)      localMin += 1440.0;
  while (localMin >= 1440)  localMin -= 1440.0;
  return (int)round(localMin);
}

// ---------------------------------------------------------------------------
//  WiFi + clock
// ---------------------------------------------------------------------------
void connectWiFi() {
  Serial.printf("WiFi: joining %s ", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.printf(" ok, IP %s\n", WiFi.localIP().toString().c_str());
}

void syncClock() {
  configTime(TIMEZONE_POSIX, "pool.ntp.org", "time.nist.gov");
  Serial.print("Clock: syncing");
  time_t now = time(nullptr);
  while (now < 8 * 3600 * 2) {   // wait until we clearly have a real time
    delay(500);
    Serial.print(".");
    now = time(nullptr);
  }
  Serial.printf(" ok, %s", ctime(&now));
}

// ---------------------------------------------------------------------------
//  Reading the meter -- Tesla Powerwall / Gateway local API
// ---------------------------------------------------------------------------
#if DATA_SOURCE == SOURCE_POWERWALL

bool powerwallLogin(String& tokenOut) {
  WiFiClientSecure client;
  client.setInsecure();               // gateway uses a self-signed cert
  client.setBufferSizes(2048, 512);
  HTTPClient https;
  String url = String("https://") + POWERWALL_HOST + "/api/login/Basic";
  if (!https.begin(client, url)) return false;
  https.addHeader("Content-Type", "application/json");
  String body = String("{\"username\":\"customer\",\"password\":\"") +
                POWERWALL_PASSWORD + "\",\"email\":\"" + POWERWALL_EMAIL +
                "\",\"force_sm_off\":false}";
  int code = https.POST(body);
  bool ok = false;
  if (code == 200) {
    JsonDocument doc;
    if (deserializeJson(doc, https.getStream()) == DeserializationError::Ok) {
      tokenOut = doc["token"].as<String>();
      ok = tokenOut.length() > 0;
    }
  } else {
    Serial.printf("Powerwall login HTTP %d\n", code);
  }
  https.end();
  return ok;
}

bool readTotals(Totals& t) {
  String token;
  if (!powerwallLogin(token)) return false;

  WiFiClientSecure client;
  client.setInsecure();
  client.setBufferSizes(2048, 512);
  HTTPClient https;

  // ---- aggregate energy meters ----
  String url = String("https://") + POWERWALL_HOST + "/api/meters/aggregates";
  if (!https.begin(client, url)) return false;
  https.addHeader("Authorization", "Bearer " + token);
  int code = https.GET();
  if (code != 200) {
    Serial.printf("Powerwall aggregates HTTP %d\n", code);
    https.end();
    return false;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, https.getStream());
  https.end();
  if (err) {
    Serial.printf("Powerwall JSON error: %s\n", err.c_str());
    return false;
  }
  t.solarWh         = doc["solar"]["energy_exported"]   | 0.0;
  t.homeWh          = doc["load"]["energy_imported"]    | 0.0;
  t.gridImportWh    = doc["site"]["energy_imported"]    | 0.0;
  t.gridExportWh    = doc["site"]["energy_exported"]    | 0.0;
  t.battChargeWh    = doc["battery"]["energy_imported"] | 0.0;
  t.battDischargeWh = doc["battery"]["energy_exported"] | 0.0;
  t.solarInstantW   = doc["solar"]["instant_power"]     | 0.0;

  // ---- battery state of charge (best-effort) ----
  String soeUrl = String("https://") + POWERWALL_HOST + "/api/system_status/soe";
  if (https.begin(client, soeUrl)) {
    https.addHeader("Authorization", "Bearer " + token);
    if (https.GET() == 200) {
      JsonDocument sdoc;
      if (deserializeJson(sdoc, https.getStream()) == DeserializationError::Ok) {
        t.batterySocPct = sdoc["percentage"] | -1.0;
      }
    }
    https.end();
  }

  t.valid = true;
  return true;
}

// ---------------------------------------------------------------------------
//  Reading the meter -- SPAN panel local API
// ---------------------------------------------------------------------------
#elif DATA_SOURCE == SOURCE_SPAN

bool readTotals(Totals& t) {
  WiFiClient client;                  // SPAN local API is plain HTTP
  HTTPClient http;
  String url = String("http://") + SPAN_HOST + "/api/v1/panel";
  if (!http.begin(client, url)) return false;
  if (strlen(SPAN_BEARER_TOKEN) > 0)
    http.addHeader("Authorization", String("Bearer ") + SPAN_BEARER_TOKEN);
  int code = http.GET();
  if (code != 200) {
    Serial.printf("SPAN panel HTTP %d\n", code);
    http.end();
    return false;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    Serial.printf("SPAN JSON error: %s\n", err.c_str());
    return false;
  }
  // SPAN's main meter measures the grid connection.
  //   producedEnergyWh  -> exported to grid
  //   consumedEnergyWh  -> imported from grid
  JsonObject mm  = doc["mainMeterEnergy"];
  t.gridExportWh = mm["producedEnergyWh"] | 0.0;
  t.gridImportWh = mm["consumedEnergyWh"] | 0.0;
  // Feedthrough = everything downstream of the panel = whole-home load.
  JsonObject ft  = doc["feedthroughEnergy"];
  t.homeWh       = ft["consumedEnergyWh"] | 0.0;
  // Without a dedicated solar circuit SPAN can't isolate production; leave 0.
  t.solarWh      = 0;
  t.valid = true;
  return true;
}

#else
#error "Set DATA_SOURCE to SOURCE_POWERWALL or SOURCE_SPAN in config.h"
#endif

// ---------------------------------------------------------------------------
//  Persisting the day's baseline across reboots
// ---------------------------------------------------------------------------
void saveState() {
  JsonDocument doc;
  doc["date"]           = day.date;
  doc["sentToday"]      = day.sentToday;
  JsonObject b          = doc["baseline"].to<JsonObject>();
  b["solar"]            = day.baseline.solarWh;
  b["home"]             = day.baseline.homeWh;
  b["gridImport"]       = day.baseline.gridImportWh;
  b["gridExport"]       = day.baseline.gridExportWh;
  b["battCharge"]       = day.baseline.battChargeWh;
  b["battDischarge"]    = day.baseline.battDischargeWh;
  File f = LittleFS.open(STATE_FILE, "w");
  if (f) { serializeJson(doc, f); f.close(); }
}

void loadState() {
  File f = LittleFS.open(STATE_FILE, "r");
  if (!f) return;
  JsonDocument doc;
  if (deserializeJson(doc, f) == DeserializationError::Ok) {
    strlcpy(day.date, doc["date"] | "", sizeof(day.date));
    day.sentToday                 = doc["sentToday"] | false;
    day.baseline.solarWh          = doc["baseline"]["solar"]         | 0.0;
    day.baseline.homeWh           = doc["baseline"]["home"]          | 0.0;
    day.baseline.gridImportWh     = doc["baseline"]["gridImport"]    | 0.0;
    day.baseline.gridExportWh     = doc["baseline"]["gridExport"]    | 0.0;
    day.baseline.battChargeWh     = doc["baseline"]["battCharge"]    | 0.0;
    day.baseline.battDischargeWh  = doc["baseline"]["battDischarge"] | 0.0;
  }
  f.close();
}

// ---------------------------------------------------------------------------
//  Build the SMS body
// ---------------------------------------------------------------------------
String buildReport(const Totals& now) {
  double solar   = (now.solarWh         - day.baseline.solarWh)         / 1000.0;
  double home    = (now.homeWh          - day.baseline.homeWh)          / 1000.0;
  double gImport = (now.gridImportWh    - day.baseline.gridImportWh)    / 1000.0;
  double gExport = (now.gridExportWh    - day.baseline.gridExportWh)    / 1000.0;
  double bCharge = (now.battChargeWh    - day.baseline.battChargeWh)    / 1000.0;
  double bDisch  = (now.battDischargeWh - day.baseline.battDischargeWh) / 1000.0;

  // Guard against tiny negatives from counter jitter.
  auto clamp0 = [](double v) { return v < 0 ? 0.0 : v; };
  solar = clamp0(solar); home = clamp0(home);
  gImport = clamp0(gImport); gExport = clamp0(gExport);
  bCharge = clamp0(bCharge); bDisch = clamp0(bDisch);

  double selfPowered = home > 0 ? (100.0 * (home - gImport) / home) : 0;
  if (selfPowered < 0)   selfPowered = 0;
  if (selfPowered > 100) selfPowered = 100;
  double savings = gExport * EXPORT_RATE_PER_KWH - gImport * IMPORT_RATE_PER_KWH;

  String r = "Home Sweet Home - daily energy\n";
  r += String(day.date) + "\n";
  r += "Solar made: " + String(solar, 1) + " kWh\n";
  r += "Home used:  " + String(home, 1) + " kWh\n";
  r += "Grid in:    " + String(gImport, 1) + " kWh\n";
  r += "Grid out:   " + String(gExport, 1) + " kWh\n";
#if DATA_SOURCE == SOURCE_POWERWALL
  r += "Batt chg/dis: " + String(bCharge, 1) + "/" + String(bDisch, 1) + " kWh\n";
  if (now.batterySocPct >= 0)
    r += "Batt now: " + String(now.batterySocPct, 0) + "%\n";
  r += "Self-powered: " + String(selfPowered, 0) + "%\n";
#endif
  r += (savings >= 0 ? "Net credit: $" : "Net cost: $") + String(fabs(savings), 2);
  return r;
}

// ---------------------------------------------------------------------------
//  Send the SMS through Twilio
// ---------------------------------------------------------------------------
bool sendSMS(const String& body) {
  WiFiClientSecure client;
  client.setInsecure();
  client.setBufferSizes(1024, 512);
  HTTPClient https;
  String url = String("https://api.twilio.com/2010-04-01/Accounts/") +
               TWILIO_ACCOUNT_SID + "/Messages.json";
  if (!https.begin(client, url)) return false;
  String auth = base64::encode(String(TWILIO_ACCOUNT_SID) + ":" + TWILIO_AUTH_TOKEN);
  https.addHeader("Authorization", "Basic " + auth);
  https.addHeader("Content-Type", "application/x-www-form-urlencoded");
  String post = "To=" + urlEncode(TWILIO_TO) +
                "&From=" + urlEncode(TWILIO_FROM) +
                "&Body=" + urlEncode(body);
  int code = https.POST(post);
  Serial.printf("Twilio HTTP %d\n", code);
  bool ok = (code == 200 || code == 201);
  if (!ok) Serial.println(https.getString());
  https.end();
  return ok;
}

// ---------------------------------------------------------------------------
//  One work cycle: poll, roll the day over, fire at sunset.
// ---------------------------------------------------------------------------
void tick() {
  time_t now = time(nullptr);
  struct tm lt;
  localtime_r(&now, &lt);

  char today[11];
  strftime(today, sizeof(today), "%Y-%m-%d", &lt);

  Totals t;
  if (!readTotals(t)) {
    Serial.println("Meter read failed; will retry next cycle.");
    return;
  }

  // New day (or first ever boot): reset the baseline to "right now".
  if (strncmp(today, day.date, sizeof(today)) != 0) {
    strlcpy(day.date, today, sizeof(day.date));
    day.baseline   = t;
    day.sentToday  = false;
    saveState();
    Serial.printf("New day %s - baseline captured.\n", today);
  }

  double tzHours = currentUtcOffsetSec() / 3600.0;
  int sunset = sunsetLocalMinutes(lt.tm_yday + 1, HOME_LATITUDE, HOME_LONGITUDE, tzHours);
  if (sunset < 0) sunset = 18 * 60;               // polar fallback: 18:00
  sunset += SUNSET_OFFSET_MIN;
  int nowMin = lt.tm_hour * 60 + lt.tm_min;

  Serial.printf("%02d:%02d local | sunset %02d:%02d | sent=%d | solar now %.0fW\n",
                lt.tm_hour, lt.tm_min, sunset / 60, sunset % 60,
                day.sentToday, t.solarInstantW);

  if (!day.sentToday && nowMin >= sunset) {
    String report = buildReport(t);
    Serial.println("---- sending ----\n" + report);
    if (sendSMS(report)) {
      day.sentToday = true;
      saveState();
      Serial.println("Sent + recorded.");
    }
  }
}

// ---------------------------------------------------------------------------
//  Arduino entry points
// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nHome Sweet Home starting...");
  LittleFS.begin();
  loadState();
  connectWiFi();
  syncClock();
  tick();                        // do one pass immediately on boot
  lastPollMs = millis();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (millis() - lastPollMs >= (unsigned long)POLL_INTERVAL_SEC * 1000UL) {
    lastPollMs = millis();
    tick();
  }
  delay(50);
}
