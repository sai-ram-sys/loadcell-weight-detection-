// /* Improved ESP32 HX711 sketch with persistent calibration + monitor mode
//    - Serial commands:
//        t        -> tare (set current reading as zero)
//        cNNN     -> calibrate using known mass (e.g. c500)
//        m        -> toggle monitor mode (prints raw + weight every 500ms)
//        s        -> show current SCALE & OFFSET
//    - Saves SCALE_FACTOR and OFFSET_VALUE across reboots using Preferences
// */

// #include <WiFi.h>
// #include <HTTPClient.h>
// #include <WiFiClientSecure.h>
// #include "HX711.h"
// #include <Preferences.h>

// Preferences prefs;

// // ---------------- USER CONFIG ----------------
// const char* WIFI_SSID = "Maanikbasha";
// const char* WIFI_PASS = "adhedhan";

// const char* API_BASE = "https://omnific-seamus-auctorial.ngrok-free.dev";
// const char* API_KEY  = "12345";

// const unsigned long POST_INTERVAL_MS = 2000; // send every 2s

// const bool USE_HTTPS = false;
// const bool USE_INSECURE = false;

// // ---------------- HX711 ----------------
// #define HX_DOUT 19
// #define HX_SCK  21
// HX711 scale;

// // Default values (will be overwritten by saved prefs if present)
// float SCALE_FACTOR = 2280.0f;
// long OFFSET_VALUE = 0L;

// // ---------------- Globals ----------------
// unsigned long lastPost = 0;
// String serialBuffer = "";
// bool monitorMode = false;
// unsigned long lastMonitorPrint = 0;

// // ---------------- Helpers ----------------
// void loadCalibration() {
//   prefs.begin("hxcal", false);
//   if (prefs.isKey("scale")) {
//     SCALE_FACTOR = prefs.getFloat("scale", SCALE_FACTOR);
//     OFFSET_VALUE = prefs.getLong("offset", OFFSET_VALUE);
//     Serial.println("Loaded saved calibration:");
//     Serial.print("  SCALE_FACTOR = "); Serial.println(SCALE_FACTOR, 6);
//     Serial.print("  OFFSET_VALUE = "); Serial.println(OFFSET_VALUE);
//   } else {
//     Serial.println("No saved calibration found, using defaults.");
//   }
//   prefs.end();
// }

// void saveCalibration() {
//   prefs.begin("hxcal", false);
//   prefs.putFloat("scale", SCALE_FACTOR);
//   prefs.putLong("offset", OFFSET_VALUE);
//   prefs.end();
//   Serial.println("Calibration saved to flash.");
// }

// void wifiConnect() {
//   WiFi.mode(WIFI_STA);
//   WiFi.begin(WIFI_SSID, WIFI_PASS);
//   Serial.print("Connecting to WiFi");
//   unsigned long start = millis();
//   while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
//     delay(300);
//     Serial.print(".");
//   }
//   Serial.println();
//   if (WiFi.status() == WL_CONNECTED) {
//     Serial.print("WiFi IP: ");
//     Serial.println(WiFi.localIP());
//   } else {
//     Serial.println("WiFi connect failed (check credentials)");
//   }
//   WiFi.setSleep(false); // improve reliability
// }

// void hx711Init() {
//   scale.begin(HX_DOUT, HX_SCK);
//   scale.set_scale(SCALE_FACTOR);
//   scale.set_offset(OFFSET_VALUE);
//   Serial.println("HX711 initialized.");
// }

// float readWeightGram() {
//   // use larger averaging (10) for stability
//   float g = scale.get_units(10);
//   return g;
// }

// long readRawAverage(int count=10) {
//   return scale.read_average(count);
// }

// long getTimestampMs() {
//   unsigned long s = (unsigned long)time(NULL);
//   unsigned long ms = (s * 1000UL) + (millis() % 1000UL);
//   return (long)ms;
// }

// String f2s(float v, int precision = 2) {
//   char buf[32];
//   dtostrf(v, 0, precision, buf);
//   return String(buf);
// }

// // ---------------- Serial commands ----------------
// void printStatus() {
//   Serial.print("SCALE_FACTOR="); Serial.println(SCALE_FACTOR, 6);
//   Serial.print("OFFSET_VALUE="); Serial.println(OFFSET_VALUE);
// }

// void processSerialCommand(const String &cmd) {
//   if (cmd.length() == 0) return;
//   if (cmd == "t") {
//     Serial.println("TARE: reading average...");
//     long raw = readRawAverage(15);
//     scale.set_offset(raw);
//     OFFSET_VALUE = raw;
//     saveCalibration();
//     Serial.print("TARE done. OFFSET set to "); Serial.println(OFFSET_VALUE);
//   } else if (cmd.charAt(0) == 'c') {
//     String num = cmd.substring(1);
//     float known = num.toFloat();
//     if (known <= 0) {
//       Serial.println("Calibration failed: provide known weight in grams, e.g. c500");
//       return;
//     }
//     Serial.print("Calibrating with known mass (g): ");
//     Serial.println(known);
//     Serial.println("Ensure scale is empty. Reading baseline average...");
//     long raw_no_load = readRawAverage(15);
//     Serial.print("Raw (no load) avg: "); Serial.println(raw_no_load);
//     Serial.println("Place the known weight now and press Enter...");
//     // wait for user to press Enter
//     while (Serial.available() == 0) delay(50);
//     while (Serial.available() > 0) Serial.read(); // flush
//     delay(800); // let it settle
//     long raw_with_mass = readRawAverage(15);
//     Serial.print("Raw with mass avg: "); Serial.println(raw_with_mass);
//     float factor = (float)(raw_with_mass - raw_no_load) / known;
//     if (factor == 0.0) {
//       Serial.println("Calibration error: factor=0");
//       return;
//     }
//     SCALE_FACTOR = factor;
//     scale.set_scale(SCALE_FACTOR);
//     // set offset to baseline raw (tare)
//     scale.set_offset(raw_no_load);
//     OFFSET_VALUE = raw_no_load;
//     saveCalibration();
//     Serial.print("Calibration complete. SCALE_FACTOR=");
//     Serial.println(SCALE_FACTOR, 6);
//     Serial.print("OFFSET=");
//     Serial.println(OFFSET_VALUE);
//   } else if (cmd == "m") {
//     monitorMode = !monitorMode;
//     Serial.print("Monitor mode ");
//     Serial.println(monitorMode ? "ON" : "OFF");
//   } else if (cmd == "s") {
//     printStatus();
//   } else {
//     Serial.print("Unknown command: "); Serial.println(cmd);
//     Serial.println("Commands: t (tare), c<grams> (calibrate), m (monitor toggle), s (show calibration)");
//   }
// }

// // ---------------- POST JSON (unchanged) ----------------
// void postJson(const String &jsonPayload) {
//   String url = String(API_BASE) + String("/ingest?key=") + String(API_KEY);
//   Serial.print("POST URL: "); Serial.println(url);
//   Serial.print("Payload: "); Serial.println(jsonPayload);

//   if (WiFi.status() != WL_CONNECTED) {
//     Serial.println("WiFi not connected, trying to reconnect...");
//     wifiConnect();
//     if (WiFi.status() != WL_CONNECTED) {
//       Serial.println("Still not connected — abort POST");
//       return;
//     }
//   }

//   if (USE_HTTPS) {
//     WiFiClientSecure client;
//     if (USE_INSECURE) client.setInsecure();
//     HTTPClient https;
//     if (!https.begin(client, url)) {
//       Serial.println("HTTPS begin failed");
//       return;
//     }
//     https.addHeader("Content-Type", "application/json");
//     int code = https.POST((uint8_t*)jsonPayload.c_str(), jsonPayload.length());
//     Serial.print("HTTP code: "); Serial.println(code);
//     String resp = https.getString();
//     Serial.print("Response: "); Serial.println(resp);
//     https.end();
//   } else {
//     HTTPClient http;
//     if (!http.begin(url)) {
//       Serial.println("HTTP begin failed");
//       return;
//     }
//     http.addHeader("Content-Type", "application/json");
//     int code = http.POST((uint8_t*)jsonPayload.c_str(), jsonPayload.length());
//     Serial.print("HTTP code: "); Serial.println(code);
//     String resp = http.getString();
//     Serial.print("Response: "); Serial.println(resp);
//     http.end();
//   }
// }

// // ---------------- Setup & Loop ----------------
// void setup() {
//   Serial.begin(115200);
//   delay(200);
//   Serial.println("ESP32 HX711 POST client starting...");

//   loadCalibration();   // load previous calibration if exists
//   wifiConnect();
//   hx711Init();

//   Serial.println("Ready. Commands: t (tare), c<grams> (calibrate), m (monitor), s (show)");
//   lastPost = millis();
// }

// void loop() {
//   while (Serial.available()) {
//     char c = Serial.read();
//     if (c == '\r') continue;
//     if (c == '\n') {
//       String cmd = serialBuffer;
//       cmd.trim();
//       if (cmd.length() > 0) processSerialCommand(cmd);
//       serialBuffer = "";
//     } else {
//       serialBuffer += c;
//     }
//   }

//   // monitor mode prints every 500ms
//   unsigned long now = millis();
//   if (monitorMode && (now - lastMonitorPrint > 500)) {
//     lastMonitorPrint = now;
//     long raw = readRawAverage(8);
//     float grams = readWeightGram();
//     Serial.print("RAW: "); Serial.print(raw);
//     Serial.print("  WEIGHT(g): "); Serial.println(grams, 3);
//   }

//   if (now - lastPost >= POST_INTERVAL_MS) {
//     lastPost = now;
//     float weight = readWeightGram();
//     long ts = getTimestampMs();

//     String json = "{";
//     json += "\"timestamp\":";
//     json += String(ts);
//     json += ",\"weight\":";
//     json += f2s(weight, 2);
//     json += "}";
//     postJson(json);
//   }

//   delay(10);
// }
// ESP32 + HX711 + Reed + NTP -> HTTP POST JSON
/* ESP32 -> Flask sender (supports http and https ngrok URLs)
   - Automatically ensures /reading is appended
   - Uses WiFiClientSecure.setInsecure() for https (testing only)
   - Prints resolved endpoint and server responses
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "HX711.h"
#include "time.h"

#define HX_DOUT 19
#define HX_SCK  21
#define REED_PIN 18  // LOW = DOOR OPEN (input with pullup)

// ===== USER SETTINGS =====
const char* ssid     = "Maanikbasha";      // <- fill your SSID
const char* password = "adhedhan";        // <- fill your Wi-Fi password

// Endpoint can be http://your-ngrok or https://your-ngrok
// The sketch will append "/reading" if missing.
const char* endpoint = "http://defiant-onita-semirhythmic.ngrok-free.dev"; // set to your ngrok URL (no /reading required)
// =========================

HX711 scale;

// debounce settings
const unsigned long DEBOUNCE_MS = 30;

// reconnect timing
const unsigned long WIFI_RECONNECT_MS = 5000;
unsigned long lastWifiCheck = 0;

// resolved endpoint as String (will include /reading)
String resolvedEndpoint;
bool endpointIsHttps = false;

void setup() {
  Serial.begin(115200);
  pinMode(REED_PIN, INPUT_PULLUP);

  // HX711 init
  scale.begin(HX_DOUT, HX_SCK);
  // If you have calibration values uncomment and set them:
  // scale.set_offset(OFFSET_RAW);
  // scale.set_scale(SCALE_FACTOR);
  scale.tare();

  // prepare endpoint string (canonicalize)
  resolvedEndpoint = String(endpoint);
  resolvedEndpoint.trim();

  // If user gave only host and a trailing slash, remove trailing slashes
  while (resolvedEndpoint.endsWith("/")) resolvedEndpoint.remove(resolvedEndpoint.length() - 1);

  // Determine scheme
  if (resolvedEndpoint.startsWith("https://")) endpointIsHttps = true;
  else endpointIsHttps = false;

  // Append /reading if not present
  if (!resolvedEndpoint.endsWith("/reading")) {
    resolvedEndpoint += "/reading";
  }

  Serial.println();
  Serial.print("Resolved endpoint: ");
  Serial.println(resolvedEndpoint);
  Serial.print("Scheme HTTPS? ");
  Serial.println(endpointIsHttps ? "YES" : "NO");

  connectWiFi();

  // NTP time (UTC)
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  if (!waitForTime(10000)) {
    Serial.println("Warning: NTP sync failed (will still try to send readings).");
  }
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.printf("Connecting to WiFi %s", ssid);
  WiFi.begin(ssid, password);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi connected.");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWiFi connect FAILED (will retry in loop).");
  }
}

bool waitForTime(unsigned long timeout_ms) {
  unsigned long start = millis();
  struct tm timeinfo;
  while (millis() - start < timeout_ms) {
    if (getLocalTime(&timeinfo)) return true;
    delay(200);
  }
  return false;
}

String getIsoUtcString() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    unsigned long ms = millis();
    return String("1970-01-01T00:00:00Z (ms:") + String(ms) + String(")");
  }
  char buf[64];
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  return String(buf);
}

// debounce reed
bool readReedDebounced() {
  bool first = digitalRead(REED_PIN);
  unsigned long start = millis();
  while (millis() - start < DEBOUNCE_MS) {
    if (digitalRead(REED_PIN) != first) {
      first = digitalRead(REED_PIN);
      start = millis();
    }
  }
  return first;
}

void sendHttp(const String &url, const String &json) {
  HTTPClient http;
  Serial.print("HTTP POST -> "); Serial.println(url);
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(json);
  if (code > 0) {
    String resp = http.getString();
    Serial.printf("Server response %d: %s\n", code, resp.c_str());
  } else {
    Serial.printf("HTTP POST failed, error: %s\n", http.errorToString(code).c_str());
  }
  http.end();
}

void sendHttps(const String &url, const String &json) {
  WiFiClientSecure *client = new WiFiClientSecure();
  client->setInsecure(); // accept any cert (ok for testing with ngrok)
  HTTPClient https;
  Serial.print("HTTPS POST -> "); Serial.println(url);
  if (https.begin(*client, url)) {
    https.addHeader("Content-Type", "application/json");
    int code = https.POST(json);
    if (code > 0) {
      String resp = https.getString();
      Serial.printf("Server response %d: %s\n", code, resp.c_str());
    } else {
      Serial.printf("HTTPS POST failed, error: %s\n", https.errorToString(code).c_str());
    }
    https.end();
  } else {
    Serial.println("https.begin() failed");
  }
  delete client;
}

void loop() {
  // wifi reconnect
  if (millis() - lastWifiCheck > WIFI_RECONNECT_MS) {
    lastWifiCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi lost. Reconnecting...");
      connectWiFi();
    }
  }

  // read HX711 (raw unless you set scale)
  long raw = scale.read();
float weight_g = abs(raw) / 1000.0;   // makes weight positive + smaller

  bool reed = readReedDebounced();
  String doorStatus = (reed == LOW) ? "OPEN" : "CLOSED";

  String ts = getIsoUtcString();
  unsigned long ms_since_boot = millis();

  String json = "{";
  json += "\"time_utc\":\"" + ts + "\",";
  json += "\"ms\":" + String(ms_since_boot) + ",";
  json += "\"weight\":" + String(weight_g, 2) + ",";
  json += "\"door\":\"" + doorStatus + "\"";
  json += "}";

  Serial.println();
  Serial.println("Sending: " + json);
  Serial.print("POST -> "); Serial.println(resolvedEndpoint);

  if (WiFi.status() == WL_CONNECTED) {
    if (endpointIsHttps) {
      sendHttps(resolvedEndpoint, json);
    } else {
      sendHttp(resolvedEndpoint, json);
    }
  } else {
    Serial.println("WiFi not connected, skipping send.");
  }


  delay(3000);
}
