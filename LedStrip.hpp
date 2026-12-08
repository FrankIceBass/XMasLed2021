#pragma once

#include <Adafruit_NeoPixel.h>
#include "Configuration.hpp"
#include "Color.hpp"

// ============================================================================
// Hardware Abstraction Layer for the NeoPixel LED Strip
// - Bounds-checked pixel writes
// - Packs RGB color once for bulk fills and skips redundant solid fills
// - Dirty-flag tracking to avoid redundant interrupt-disabling show() calls
// - Frame-rate guard to keep ESP8266 WiFi interrupts healthy
// ============================================================================
class LedStrip {
public:
  LedStrip(uint16_t ledCount, uint8_t pin, neoPixelType type = NEO_RGB + NEO_KHZ800)
      : strip_(ledCount, pin, type),
        dirty_(false),
        solidKnown_(false),
        lastSolidColor_(Colors::Black),
        lastShowMs_(0) {}

  void begin(uint8_t brightness = Config::Led::kDefaultBrightness) {
    strip_.begin();
    strip_.setBrightness(brightness);
    clear();
    forceShow(millis());
  }

  uint16_t count() const {
    return strip_.numPixels();
  }

  void setBrightness(uint8_t brightness) {
    strip_.setBrightness(brightness);
    dirty_ = true;
  }

  void clear() {
    if (solidKnown_ && lastSolidColor_ == Colors::Black) {
      return;
    }
    strip_.clear();
    solidKnown_ = true;
    lastSolidColor_ = Colors::Black;
    dirty_ = true;
  }

  void setPixel(uint16_t index, const RgbColor& color) {
    if (index >= strip_.numPixels()) {
      return;
    }
    strip_.setPixelColor(index, color.r, color.g, color.b);
    solidKnown_ = false;
    dirty_ = true;
  }

  void fill(const RgbColor& color) {
    if (solidKnown_ && lastSolidColor_ == color) {
      return; // Skip redundant buffer fill & show() when color didn't change
    }
    strip_.fill(strip_.Color(color.r, color.g, color.b), 0, strip_.numPixels());
    solidKnown_ = true;
    lastSolidColor_ = color;
    dirty_ = true;
  }

  void fillAlternating(const RgbColor& evenColor, const RgbColor& oddColor) {
    const uint32_t cEven = strip_.Color(evenColor.r, evenColor.g, evenColor.b);
    const uint32_t cOdd  = strip_.Color(oddColor.r, oddColor.g, oddColor.b);
    const uint16_t n = strip_.numPixels();
    for (uint16_t i = 0; i < n; ++i) {
      strip_.setPixelColor(i, ((i & 1U) == 0U) ? cEven : cOdd);
    }
    solidKnown_ = false;
    dirty_ = true;
  }

  // Pushes buffered pixels to hardware only when dirty and frame interval elapsed
  void flush(uint32_t nowMs) {
    if (!dirty_) {
      return;
    }
    if ((nowMs - lastShowMs_) < Config::Led::kMinFrameIntervalMs) {
      return;
    }
    forceShow(nowMs);
  }

  void forceShow(uint32_t nowMs) {
    strip_.show();
    dirty_ = false;
    lastShowMs_ = nowMs;
  }

private:
  Adafruit_NeoPixel strip_;
  bool              dirty_;
  bool              solidKnown_;
  RgbColor          lastSolidColor_;
  uint32_t          lastShowMs_;
};
