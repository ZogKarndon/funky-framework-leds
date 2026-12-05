/*
 * funky-framework-leds — stand-alone flowing animation for Framework 16
 * RGB LED Matrix modules (Joe Schroedl Rev 2 / NeoPixel on RP2040).
 *
 * Animation runs on-device without a host. USB CDC serial accepts power
 * and brightness commands (see docs/PROTOCOL.md).
 *
 * Build/flash with PlatformIO (see firmware/platformio.ini and README).
 */

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>
#include <math.h>
#include <stdlib.h>
#include <strings.h>
#include "pico/bootrom.h"
#include "config.h"

#define NEO_TYPE (NEO_GRB + NEO_KHZ800)

Adafruit_NeoPixel strips[NUM_STRIPS] = {
  Adafruit_NeoPixel(NUM_LEDS_PER_STRIP, STRIP_PINS[0], NEO_TYPE),
  Adafruit_NeoPixel(NUM_LEDS_PER_STRIP, STRIP_PINS[1], NEO_TYPE),
  Adafruit_NeoPixel(NUM_LEDS_PER_STRIP, STRIP_PINS[2], NEO_TYPE),
  Adafruit_NeoPixel(NUM_LEDS_PER_STRIP, STRIP_PINS[3], NEO_TYPE),
  Adafruit_NeoPixel(NUM_LEDS_PER_STRIP, STRIP_PINS[4], NEO_TYPE),
  Adafruit_NeoPixel(NUM_LEDS_PER_STRIP, STRIP_PINS[5], NEO_TYPE),
  Adafruit_NeoPixel(NUM_LEDS_PER_STRIP, STRIP_PINS[6], NEO_TYPE),
  Adafruit_NeoPixel(NUM_LEDS_PER_STRIP, STRIP_PINS[7], NEO_TYPE),
};

static bool powerOn = true;
static uint8_t brightness = DEFAULT_BRIGHTNESS;
static uint16_t animPhase = 0;
static unsigned long lastFrameMs = 0;

static char lineBuf[64];
static uint8_t lineLen = 0;

static void applyBrightness();
static void clearAll();
static void showAll();
static void xyToStripPixel(uint8_t x, uint8_t y, uint8_t &strip, uint16_t &led);
static void setVisualPixel(uint8_t x, uint8_t y, uint8_t r, uint8_t g, uint8_t b);
static void renderFlowFrame();
static void handleLine(char *line);
static void processSerial();
static void replyOk();
static void replyStatus();
static void replyErr(const char *msg);

void setup() {
  for (uint8_t i = 0; i < NUM_STRIPS; i++) {
    strips[i].begin();
    strips[i].clear();
  }
  applyBrightness();
  showAll();

  Serial.begin(SERIAL_BAUD);
  Serial.println(F("FUNKY FW16 RGB ready"));
  replyStatus();
  lastFrameMs = millis();
}

void loop() {
  processSerial();

  const unsigned long now = millis();
  if ((uint16_t)(now - lastFrameMs) >= FRAME_MS) {
    lastFrameMs = now;
    if (powerOn) {
      renderFlowFrame();
      animPhase++;
    }
  }
}

static void applyBrightness() {
  for (uint8_t i = 0; i < NUM_STRIPS; i++) {
    strips[i].setBrightness(brightness);
  }
}

static void clearAll() {
  for (uint8_t i = 0; i < NUM_STRIPS; i++) {
    strips[i].clear();
  }
}

static void showAll() {
  for (uint8_t i = 0; i < NUM_STRIPS; i++) {
    strips[i].show();
  }
}

// Map visual (x,y) on the 9×32 panel to (strip, led) on 8×36 wiring.
// Each strip is one 9×4 band; bands stack in Y. See docs/LED_MAP.md.
//
// Column 0 on every strip uses LEDs 0, 8, 17, 26 (user-verified). Other
// columns are the same row starts + x. Row starts are NOT a uniform *9
// pitch (that would be 0,9,18,27); they follow the physical chain folds.
static void xyToStripPixel(uint8_t x, uint8_t y, uint8_t &strip, uint16_t &led) {
  static const uint8_t kRowStart[BAND_ROWS] = {0, 8, 17, 26};
  strip = (uint8_t)(y / BAND_ROWS);
  const uint8_t localY = (uint8_t)(y % BAND_ROWS);
  led = (uint16_t)kRowStart[localY] + x;
}

static void setVisualPixel(uint8_t x, uint8_t y, uint8_t r, uint8_t g, uint8_t b) {
  uint8_t strip;
  uint16_t led;
  xyToStripPixel(x, y, strip, led);
  if (strip < NUM_STRIPS && led < NUM_LEDS_PER_STRIP) {
    strips[strip].setPixelColor(led, r, g, b);
  }
}

// Pacifica-inspired soft bars on the visual 9×32 map.
// Borrowed from cosmic-unicorn-animartrix pacifica.hpp:
//   • three layered swells at different speeds / spatial freqs
//   • standing-wave sway (sin(across)*sin(t)) — morphs in place
//   • foam brightening at crests
//   • deep-blue → sea-green → foam palette (values from 77786a2-era look)
// Slow cycles (millis):
//   • colors: hue-rotate that Pacifica palette through a full rainbow every
//     COLOR_PERIOD_MS (2 min); travel 0 keeps the usual blue start
//   • waves: swell orientation rotates 360° every WAVE_ROTATE_MS (5 min)
// Mapping still via xyToStripPixel; brightness 16/48 unchanged.
static void rgbToHsv(float r, float g, float b, float &h, float &s, float &v) {
  const float maxc = fmaxf(r, fmaxf(g, b));
  const float minc = fminf(r, fminf(g, b));
  v = maxc;
  const float d = maxc - minc;
  if (maxc <= 1e-6f) {
    h = 0.0f;
    s = 0.0f;
    return;
  }
  s = d / maxc;
  if (d <= 1e-6f) {
    h = 0.0f;
    return;
  }
  if (maxc == r) {
    h = (g - b) / d + (g < b ? 6.0f : 0.0f);
  } else if (maxc == g) {
    h = (b - r) / d + 2.0f;
  } else {
    h = (r - g) / d + 4.0f;
  }
  h /= 6.0f;
}

static void hsvToRgb(float h, float s, float v, float &r, float &g, float &b) {
  h = h - floorf(h);
  const float sector = floorf(h * 6.0f);
  const float frac = h * 6.0f - sector;
  const float p = v * (1.0f - s);
  const float q = v * (1.0f - frac * s);
  const float t = v * (1.0f - (1.0f - frac) * s);
  switch ((int)sector % 6) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
  }
}

static void pacificaShadeRgb(float shade, float &pr, float &pg, float &pb) {
  if (shade < kShadeStopA) {
    const float f = shade / kShadeStopA;
    pr = kPal0R + (kPal1R - kPal0R) * f;
    pg = kPal0G + (kPal1G - kPal0G) * f;
    pb = kPal0B + (kPal1B - kPal0B) * f;
  } else if (shade < kShadeStopB) {
    const float f = (shade - kShadeStopA) / (kShadeStopB - kShadeStopA);
    pr = kPal1R + (kPal2R - kPal1R) * f;
    pg = kPal1G + (kPal2G - kPal1G) * f;
    pb = kPal1B + (kPal2B - kPal1B) * f;
  } else if (shade < kShadeStopC) {
    const float f = (shade - kShadeStopB) / (kShadeStopC - kShadeStopB);
    pr = kPal2R + (kPal3R - kPal2R) * f;
    pg = kPal2G + (kPal3G - kPal2G) * f;
    pb = kPal2B + (kPal3B - kPal2B) * f;
  } else {
    const float f = (shade - kShadeStopC) / (1.0f - kShadeStopC);
    pr = kPal3R + (kPal4R - kPal3R) * f;
    pg = kPal3G + (kPal4G - kPal3G) * f;
    pb = kPal3B + (kPal4B - kPal3B) * f;
  }
}

static void renderFlowFrame() {
  const float t = (float)animPhase * kAnimPhaseScale;
  const unsigned long nowMs = millis();
  // 2-min rainbow as designed: absolute hue = blue start + travel.
  const float colorHue =
      kHueStartBlue +
      (float)(nowMs % COLOR_PERIOD_MS) / (float)COLOR_PERIOD_MS;
  const float waveAngle =
      (float)(nowMs % WAVE_ROTATE_MS) / (float)WAVE_ROTATE_MS * kTwoPi;
  const float ca = cosf(waveAngle);
  const float sa = sinf(waveAngle);
  const float period =
      sqrtf((float)MATRIX_WIDTH * (float)MATRIX_WIDTH +
            (float)MATRIX_HEIGHT * (float)MATRIX_HEIGHT);
  const float midX = 0.5f * (float)MATRIX_WIDTH;
  const float midY = 0.5f * (float)MATRIX_HEIGHT;

  for (uint8_t i = 0; i < NUM_STRIPS; i++) {
    strips[i].clear();
  }

  for (uint8_t y = 0; y < MATRIX_HEIGHT; y++) {
    const float yf = (float)y;
    const float cy = yf + 0.5f - midY;
    const float widthScale =
        1.0f + kWidthBreatheAmp * sinf(yf * kWidthBreatheFreq);

    for (uint8_t x = 0; x < MATRIX_WIDTH; x++) {
      const float cx = (float)x + 0.5f - midX;
      const float along = cx * ca + cy * sa;
      const float across = -cx * sa + cy * ca;

      float depth = 0.0f;
      float foam = 0.0f;

      for (uint8_t L = 0; L < 3; L++) {
        const float sway = kLayerSwayAmp[L] * sinf(across * kLayerAcrossFreq[L]) *
                           sinf(t * kLayerSwayT[L] + kLayerPhase[L]);
        float crest = fmodf(t * kLayerSpeed[L] * period +
                                kLayerPhase[L] * kCrestPhaseScale + sway,
                            period);
        if (crest < 0.0f) {
          crest += period;
        }

        float alongMod = fmodf(along, period);
        if (alongMod < 0.0f) {
          alongMod += period;
        }
        float d = fabsf(alongMod - crest);
        const float wrap = period - d;
        if (wrap < d) {
          d = wrap;
        }

        const float hw = kLayerHalfW[L] * widthScale;
        float w = 0.0f;
        if (d < hw) {
          const float u = 1.0f - d / hw;
          w = u * u * (3.0f - 2.0f * u);  // smoothstep
        }
        depth += kLayerWeight[L] * w;
        const float crestLift =
            w * kFoamCrestBase +
            (L == 0 ? w * kFoamCrestPrimaryBoost : 0.0f) - kFoamCrestBias;
        if (crestLift > 0.0f) {
          foam += crestLift * kFoamAccumGain * kLayerWeight[L];
        }
      }

      if (depth < kDepthFoamEpsilon && foam < kDepthFoamEpsilon) {
        continue;
      }
      if (depth > 1.0f) {
        depth = 1.0f;
      }
      if (foam > 1.0f) {
        foam = 1.0f;
      }

      float shade =
          depth * (kShadeDepthBase +
                   kShadeDepthYGain * (yf / (float)(MATRIX_HEIGHT - 1)));
      shade += foam * kShadeFoamGain;
      if (shade > 1.0f) {
        shade = 1.0f;
      }

      // Restored Pacifica navy→teal→seafoam stops, then foam whitening + bri.
      float pr, pg, pb;
      pacificaShadeRgb(shade, pr, pg, pb);
      pr += (1.0f - pr) * foam * kFoamWhitenR;
      pg += (1.0f - pg) * foam * kFoamWhitenG;
      pb += (1.0f - pb) * foam * kFoamWhitenB;
      const float bri = kBriBase + kBriShadeGain * shade;
      pr *= bri;
      pg *= bri;
      pb *= bri;

      // Keep 2-min rainbow: shift Pacifica hue relative to blue start + travel.
      float hh, ss, vv;
      rgbToHsv(pr, pg, pb, hh, ss, vv);
      hh = colorHue + (hh - kHueStartBlue) + kHueAcrossSpread * (across / period) +
           kHueFoamShift * foam;
      hsvToRgb(hh, ss, vv, pr, pg, pb);

      const uint8_t r = (uint8_t)lroundf(pr * 255.0f);
      const uint8_t g = (uint8_t)lroundf(pg * 255.0f);
      const uint8_t b = (uint8_t)lroundf(pb * 255.0f);
      setVisualPixel(x, y, r, g, b);
    }
  }
  showAll();
}

static void replyOk() {
  Serial.println(F("OK"));
}

static void replyStatus() {
  Serial.print(F("STATUS power="));
  Serial.print(powerOn ? F("on") : F("off"));
  Serial.print(F(" brightness="));
  Serial.println(brightness);
}

static void replyErr(const char *msg) {
  Serial.print(F("ERR "));
  Serial.println(msg);
}

static void handleLine(char *line) {
  while (*line == ' ' || *line == '\t') {
    line++;
  }
  size_t n = strlen(line);
  while (n > 0 && (line[n - 1] == ' ' || line[n - 1] == '\t' ||
                   line[n - 1] == '\r')) {
    line[--n] = '\0';
  }
  if (n == 0) {
    return;
  }

  if (strcasecmp(line, "ON") == 0) {
    powerOn = true;
    replyOk();
    replyStatus();
    return;
  }
  if (strcasecmp(line, "OFF") == 0) {
    powerOn = false;
    clearAll();
    showAll();
    replyOk();
    replyStatus();
    return;
  }
  if (strcasecmp(line, "STATUS") == 0 || strcasecmp(line, "GET") == 0) {
    replyStatus();
    return;
  }
  if (strcasecmp(line, "BOOT") == 0 || strcasecmp(line, "BOOTLOADER") == 0) {
    replyOk();
    Serial.flush();
    delay(50);
    reset_usb_boot(0, 0);
    return;
  }
  if (strncasecmp(line, "BRIGHTNESS ", 11) == 0 ||
      strncasecmp(line, "BRIGHT ", 7) == 0) {
    const char *arg =
        (strncasecmp(line, "BRIGHTNESS ", 11) == 0) ? line + 11 : line + 7;
    while (*arg == ' ') {
      arg++;
    }
    char *end = nullptr;
    long v = strtol(arg, &end, 10);
    if (end == arg || v < 0 || v > MAX_BRIGHTNESS) {
      replyErr("brightness must be 0-48");
      return;
    }
    brightness = (uint8_t)v;
    applyBrightness();
    if (!powerOn) {
      clearAll();
      showAll();
    }
    replyOk();
    replyStatus();
    return;
  }
  if (strcasecmp(line, "HELP") == 0) {
    Serial.println(F("Commands: ON | OFF | BRIGHTNESS <0-48> | STATUS | BOOT | HELP"));
    return;
  }

  replyErr("unknown command (try HELP)");
}

static void processSerial() {
  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    if (c == '\n') {
      lineBuf[lineLen] = '\0';
      handleLine(lineBuf);
      lineLen = 0;
    } else if (c == '\r') {
      // ignore
    } else if (lineLen + 1 < sizeof(lineBuf)) {
      lineBuf[lineLen++] = c;
    } else {
      lineLen = 0;
      replyErr("line too long");
      while (Serial.available() > 0 && Serial.peek() != '\n') {
        Serial.read();
      }
    }
  }
}
