#include "HX711.h"

#define DOUT_PIN 19
#define SCK_PIN  21
#define REED_PIN 18   // door switch, INPUT_PULLUP: LOW = open

HX711 scale;

// Calibration - replace with your real numbers
const long OFFSET_RAW    = -368663;   // <<-- replace
const float SCALE_FACTOR = 0.48400000;      // <<-- replace

// thresholds & timing - tune these
const float REMOVE_THRESHOLD    = 20.0;   // grams change to consider removal
const float REFILL_THRESHOLD    = 20.0;   // grams change to consider refill
const float OUT_THRESHOLD       = 5.0;    // stock-out threshold
const int   SMOOTH_WINDOW       = 8;
const int   SUSTAIN_COUNT       = 3;      // consecutive confirmations required
const unsigned long DEBOUNCE_MS = 1500;   // global debounce between events
const int   STABLE_COUNT        = 8;      // readings to consider baseline stable
const unsigned long LOOP_DELAY  = 200;    // ms

// smoothing buffer
float buf[SMOOTH_WINDOW];
int bufIdx = 0;
bool bufFull = false;

// sustain counters
int positiveSustain = 0;
int negativeSustain = 0;
unsigned long lastEventTime = 0;

// baseline tracking
float lastStableWeight = 0.0;
int stableCounter = 0;

void setup() {
  Serial.begin(115200);
  delay(300);
  pinMode(REED_PIN, INPUT_PULLUP);
  scale.begin(DOUT_PIN, SCK_PIN);
  if (!scale.is_ready()) {
    Serial.println("HX711 not ready. Check wiring.");
    while (1) delay(500);
  }
  // Initialize smoothing buffer with current reading
  float start = getWeight();
  for (int i=0;i<SMOOTH_WINDOW;i++) buf[i] = start;
  lastStableWeight = start;
  Serial.println("Ready. Initial weight:");
  Serial.println(start, 2);
}

float rawToGrams(long raw) {
  return float(raw - OFFSET_RAW) / SCALE_FACTOR;
}

float getWeight() {
  long rawAvg = scale.read_average(8);
  return rawToGrams(rawAvg);
}

float getSmoothed() {
  float w = getWeight();
  buf[bufIdx++] = w;
  if (bufIdx >= SMOOTH_WINDOW) { bufIdx = 0; bufFull = true; }
  int n = bufFull ? SMOOTH_WINDOW : bufIdx;
  float s = 0;
  if (n==0) return w;
  for (int i=0;i<n;i++) s += buf[i];
  return s / float(n);
}

// call this when an event is confirmed (publish later)
void handleEvent(const char* evtType, float delta, bool normal) {
  Serial.print("EVENT: ");
  Serial.print(evtType);
  Serial.print(normal ? " (normal)" : " (SUSPICIOUS)");
  Serial.print("  delta=");
  Serial.print(delta, 2);
  Serial.print(" g  weight=");
  Serial.println(lastStableWeight, 2);
  lastEventTime = millis();
}

void loop() {
  if (!scale.is_ready()) {
    Serial.println("HX711 not ready");
    delay(500);
    return;
  }

  float w = getSmoothed();
  bool doorOpen = (digitalRead(REED_PIN) == LOW); // LOW = open
  float delta = w - lastStableWeight;
  unsigned long now = millis();

  // update stable baseline if readings are steady (no big change)
  if (fabs(delta) < 2.0) { // small tolerance for "stable"
    stableCounter++;
    if (stableCounter >= STABLE_COUNT) {
      lastStableWeight = w; // accept new baseline
      stableCounter = STABLE_COUNT; // cap
    }
  } else {
    stableCounter = 0;
  }

  Serial.print("w=");
  Serial.print(w, 2);
  Serial.print(" g  lastStable=");
  Serial.print(lastStableWeight, 2);
  Serial.print("  delta=");
  Serial.print(delta, 2);
  Serial.print("  Door=");
  Serial.println(doorOpen ? "OPEN" : "CLOSED");

  // Only consider new events if debounce elapsed
  if (now - lastEventTime > DEBOUNCE_MS) {
    // Removal candidate (negative delta)
    if (delta <= -REMOVE_THRESHOLD) {
      negativeSustain++;
      positiveSustain = 0;
    }
    // Refill candidate (positive delta)
    else if (delta >= REFILL_THRESHOLD) {
      positiveSustain++;
      negativeSustain = 0;
    } else {
      // reset if change not sustained
      positiveSustain = 0;
      negativeSustain = 0;
    }

    // Confirm removal
    if (negativeSustain >= SUSTAIN_COUNT) {
      bool normal = doorOpen; // if door open -> normal remove; else suspicious
      handleEvent("STOCK_REMOVED", delta, normal);
      // commit baseline to this new weight after removal
      lastStableWeight = w;
      negativeSustain = 0;
      positiveSustain = 0;
    }

    // Confirm refill
    if (positiveSustain >= SUSTAIN_COUNT) {
      bool normal = doorOpen; // if door open -> likely normal refill
      // If door closed but refill happened, mark suspicious but allow event
      handleEvent("STOCK_REFILLED", delta, normal);
      lastStableWeight = w;
      negativeSustain = 0;
      positiveSustain = 0;
    }

    // Stock out detection (sustained very low weight)
    if (w <= OUT_THRESHOLD && (now - lastEventTime > DEBOUNCE_MS)) {
      handleEvent("STOCK_OUT", -lastStableWeight, true);
      lastStableWeight = w;
    }
  }

  delay(LOOP_DELAY);
}
