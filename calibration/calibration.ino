/* HX711 Perfect One-Shot Calibration + Save to Preferences
   For ESP32 + HX711.
   - Set KNOWN_MASS_GRAMS to the exact known mass in grams you will place. 
   - Optional: set TEST_MASS_GRAMS > 0 to run a verification step automatically.
   After run the sketch prints offset_raw and scale_factor and saves them to NVS (Preferences).
*/

#include "HX711.h"
#include <Preferences.h>

#define DOUT_PIN 19
#define SCK_PIN  21

// ---------- CONFIGURE THESE BEFORE UPLOADING ----------
const float KNOWN_MASS_GRAMS = 500.0;   // exact mass you will place for calibration (grams)
const float TEST_MASS_GRAMS  = 0.0;     // optional verification mass (grams). 0.0 => skip test
// -----------------------------------------------------

HX711 scale;
Preferences prefs;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== HX711 Perfect Calibration (ESP32) ===");
  Serial.print("Configured known mass: "); Serial.print(KNOWN_MASS_GRAMS); Serial.println(" g");
  if (TEST_MASS_GRAMS > 0.0) {
    Serial.print("Configured test mass: "); Serial.print(TEST_MASS_GRAMS); Serial.println(" g");
  } else {
    Serial.println("Test mass disabled (set TEST_MASS_GRAMS > 0 to enable).");
  }

  // initialize HX711
  scale.begin(DOUT_PIN, SCK_PIN);
  if (!scale.is_ready()) {
    Serial.println("ERROR: HX711 not ready. Check wiring and power. Exiting.");
    while (1) delay(1000);
  }

  // Use a scale factor of 1 during calibration and tare to ensure consistent baseline
  scale.set_scale(1.0);
  scale.tare();
  delay(500);

  Serial.println("\nSTEP 1: Ensure scale has NOTHING on it. (remove all items)");
  Serial.println("Waiting 5 seconds for the system to settle...");
  delay(5000);

  // Read a stable offset (average many samples)
  const int AVG_SAMPLES = 80;
  long offset_raw = scale.read_average(AVG_SAMPLES);
  Serial.print("Measured OFFSET_RAW (avg "); Serial.print(AVG_SAMPLES); Serial.print(") = ");
  Serial.println(offset_raw);

  // STEP 2: ask to place known mass
  Serial.print("\nSTEP 2: Place a KNOWN mass of exactly ");
  Serial.print(KNOWN_MASS_GRAMS); Serial.println(" g on the scale NOW.");
  Serial.println("Waiting 8 seconds for settling...");
  delay(8000);

  long raw_with_weight = scale.read_average(AVG_SAMPLES);
  Serial.print("Measured RAW_WITH_KNOWN_MASS (avg "); Serial.print(AVG_SAMPLES); Serial.print(") = ");
  Serial.println(raw_with_weight);

  // compute scale factor: raw delta per gram
  float scale_factor = float(raw_with_weight - offset_raw) / KNOWN_MASS_GRAMS;

  Serial.println("\n---- CALIBRATION RESULT ----");
  Serial.print("offset_raw = "); Serial.println(offset_raw);
  Serial.print("raw_with_weight = "); Serial.println(raw_with_weight);
  Serial.print("scale_factor (raw counts per gram) = "); Serial.println(scale_factor, 8);
  Serial.println("-----------------------------");

  // Save to Preferences (NVS)
  prefs.begin("calib", false);
  prefs.putLong("offset_raw", offset_raw);
  prefs.putFloat("scale_factor", scale_factor);
  prefs.end();
  Serial.println("Calibration values SAVED to Preferences (NVS).");

  // Optional verification with TEST_MASS_GRAMS
  if (TEST_MASS_GRAMS > 0.0) {
    Serial.println("\nSTEP 3: Verification - Place TEST mass now.");
    delay(5000);
    long raw_test = scale.read_average(AVG_SAMPLES);
    float measured_grams = float(raw_test - offset_raw) / scale_factor;
    Serial.print("Measured raw (test) = "); Serial.println(raw_test);
    Serial.print("Measured weight (g) = "); Serial.println(measured_grams, 3);
    float error_pct = 100.0 * (measured_grams - TEST_MASS_GRAMS) / TEST_MASS_GRAMS;
    Serial.print("Expected = "); Serial.print(TEST_MASS_GRAMS); Serial.print(" g  |  Error = ");
    Serial.print(error_pct, 3); Serial.println(" %");
  }

  Serial.println("\nCalibration done. Copy offset_raw & scale_factor to your production sketch (or read from Preferences).");
  Serial.println("Example read code in production sketch:");
  Serial.println("  Preferences p; p.begin(\"calib\", true);");
  Serial.println("  long offset = p.getLong(\"offset_raw\", 0);");
  Serial.println("  float factor = p.getFloat(\"scale_factor\", 1.0); p.end();");

  // Stop here so you can copy values. If you want the device to continue running, remove this while loop.
  while (1) { delay(1000); }
}

void loop() {
  // not used (calibration is one-shot)
  delay(1000);
}
