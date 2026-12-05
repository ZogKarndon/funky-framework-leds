#pragma once

// Framework 16 RGB LED Matrix (Joe Schroedl Rev 2) pinout & layout.
// Electrical: 8 NeoPixel strips × 36 LEDs (stock Adalight / GPIO 15..8).
// Visual: 9×32 — eight stacked 9×4 bands (one band per strip).
// https://github.com/corndog2000/adalight-multi-strip

#include <stdint.h>

static const uint16_t NUM_LEDS_PER_STRIP = 36;
static const uint8_t NUM_STRIPS = 8;
static const uint16_t TOTAL_LEDS = NUM_LEDS_PER_STRIP * NUM_STRIPS;  // 288

// Visual panel coordinates (animation space).
static const uint8_t MATRIX_WIDTH = 9;    // columns
static const uint8_t MATRIX_HEIGHT = 32;  // rows (8 bands × 4)
static const uint8_t BAND_ROWS = 4;       // rows per strip / 9×4 block
static const uint8_t BAND_COLS = 9;       // cols per strip / 9×4 block

// Strip data pins: strip 0 (top band) → GPIO15 … strip 7 (bottom) → GPIO8.
static const uint8_t STRIP_PINS[NUM_STRIPS] = {15, 14, 13, 12, 11, 10, 9, 8};

// Soft default; hard cap keeps modules within a gentle current budget.
static const uint8_t DEFAULT_BRIGHTNESS = 16;
static const uint8_t MAX_BRIGHTNESS = 48;

// Slow animation periods (wall-clock via millis).
static const unsigned long COLOR_PERIOD_MS = 120000UL;  // full rainbow / 2 min
static const unsigned long WAVE_ROTATE_MS = 300000UL;   // swell axis 360° / 5 min

// Pacifica layer / color tuning.
// Palette/foam/bri values restored from the pre-HSV look (commit 77786a2 era);
// hue is still walked through a full rainbow every COLOR_PERIOD_MS from blue.
static const float kTwoPi = 6.2831853f;
static const float kAnimPhaseScale = 0.045f;
static const float kHueStartBlue = 0.61f;  // docs: Pacifica start; travel adds to hue
static const float kHueAcrossSpread = 0.06f;
static const float kHueFoamShift = 0.03f;
static const float kShadeDepthBase = 0.82f;
static const float kShadeDepthYGain = 0.18f;
static const float kShadeFoamGain = 0.30f;
static const float kFoamWhitenR = 0.75f;
static const float kFoamWhitenG = 0.80f;
static const float kFoamWhitenB = 0.70f;
static const float kBriBase = 0.50f;
static const float kBriShadeGain = 0.50f;
static const float kWidthBreatheAmp = 0.15f;
static const float kWidthBreatheFreq = 0.20f;
static const float kCrestPhaseScale = 1.3f;
static const float kFoamCrestBase = 0.65f;
static const float kFoamCrestPrimaryBoost = 0.20f;
static const float kFoamCrestBias = 0.35f;
static const float kFoamAccumGain = 1.8f;
static const float kDepthFoamEpsilon = 0.02f;
// Pacifica shade stops + RGB corners (navy → teal → seafoam).
static const float kShadeStopA = 0.25f;
static const float kShadeStopB = 0.55f;
static const float kShadeStopC = 0.80f;
static const float kPal0R = 0.02f, kPal0G = 0.05f, kPal0B = 0.14f;
static const float kPal1R = 0.00f, kPal1G = 0.12f, kPal1B = 0.36f;
static const float kPal2R = 0.02f, kPal2G = 0.42f, kPal2B = 0.50f;
static const float kPal3R = 0.20f, kPal3G = 0.70f, kPal3B = 0.62f;
static const float kPal4R = 0.65f, kPal4G = 0.90f, kPal4B = 0.88f;
static const float kLayerSpeed[3] = {0.55f, -0.38f, 0.22f};
static const float kLayerHalfW[3] = {2.1f, 1.6f, 1.35f};
static const float kLayerWeight[3] = {0.50f, 0.32f, 0.22f};
static const float kLayerSwayAmp[3] = {0.55f, 0.40f, 0.28f};
static const float kLayerAcrossFreq[3] = {0.22f, 0.35f, 0.48f};
static const float kLayerSwayT[3] = {0.70f, 1.15f, 1.60f};
static const float kLayerPhase[3] = {0.0f, 2.1f, 4.0f};

static const unsigned long SERIAL_BAUD = 115200;
static const uint16_t FRAME_MS = 33;  // ~30 FPS
