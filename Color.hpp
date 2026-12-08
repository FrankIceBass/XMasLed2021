#pragma once

#include <Arduino.h>

// ============================================================================
// Tipo valore leggero per colori RGB (ottimizzato per ESP8266 Xtensa LX106)
//
// - Zero operazioni in virgola mobile (l'ESP8266 non possiede FPU).
// - Zero divisioni intere hardware (usa bit-shift e formule esatte div255).
// - Include curve d'onda morbide (triWave8 / wave8) per animazioni organiche.
// ============================================================================
struct RgbColor {
  uint8_t r;
  uint8_t g;
  uint8_t b;

  constexpr RgbColor() : r(0), g(0), b(0) {}
  constexpr RgbColor(uint8_t red, uint8_t green, uint8_t blue)
      : r(red), g(green), b(blue) {}

  constexpr bool operator==(const RgbColor& other) const {
    return r == other.r && g == other.g && b == other.b;
  }

  constexpr bool operator!=(const RgbColor& other) const {
    return !(*this == other);
  }

  // Divisione esatta per 255 senza istruzione di divisione hardware
  static constexpr uint8_t div255(uint16_t x) {
    return static_cast<uint8_t>((x + 128U + ((x + 128U) >> 8)) >> 8);
  }

  // Onda triangolare 0..255..0 su fase 0..255 (solo bit-shift, ~2 cicli CPU)
  static constexpr uint8_t triWave8(uint8_t phase) {
    return (phase & 0x80U)
               ? static_cast<uint8_t>((255U - phase) << 1)
               : static_cast<uint8_t>(phase << 1);
  }

  // Onda morbida simil-sinusoidale 0..255..0 (ease-in-out quadratica su triWave8)
  static constexpr uint8_t wave8(uint8_t phase) {
    return ease8InOut(triWave8(phase));
  }

  // Scala la luminosità del colore per un fattore 0..255 (senza divisioni)
  constexpr RgbColor scaled(uint8_t factor) const {
    return RgbColor(
      div255(static_cast<uint16_t>(r) * factor),
      div255(static_cast<uint16_t>(g) * factor),
      div255(static_cast<uint16_t>(b) * factor)
    );
  }

  // Somma additiva con saturazione a 255 (utile per sovrapporre scie e lampi)
  static constexpr RgbColor addSaturated(const RgbColor& a, const RgbColor& b) {
    return RgbColor(
      satAdd(a.r, b.r),
      satAdd(a.g, b.g),
      satAdd(a.b, b.b)
    );
  }

  // Interpolazione lineare tra due colori per t in 0..255 (senza divisioni)
  static constexpr RgbColor lerp(const RgbColor& from, const RgbColor& to, uint8_t t) {
    return RgbColor(
      lerpChannel(from.r, to.r, t),
      lerpChannel(from.g, to.g, t),
      lerpChannel(from.b, to.b, t)
    );
  }

  // Classica ruota colori arcobaleno NeoPixel (0..255)
  static RgbColor fromWheel(uint8_t pos) {
    pos = static_cast<uint8_t>(255U - pos);
    if (pos < 85U) {
      const uint8_t p3 = static_cast<uint8_t>(pos * 3U);
      return RgbColor(static_cast<uint8_t>(255U - p3), 0, p3);
    }
    if (pos < 170U) {
      const uint8_t p3 = static_cast<uint8_t>((pos - 85U) * 3U);
      return RgbColor(0, p3, static_cast<uint8_t>(255U - p3));
    }
    const uint8_t p3 = static_cast<uint8_t>((pos - 170U) * 3U);
    return RgbColor(p3, static_cast<uint8_t>(255U - p3), 0);
  }

private:
  static constexpr uint8_t satAdd(uint8_t a, uint8_t b) {
    return (static_cast<uint16_t>(a) + b > 255U) ? 255U : static_cast<uint8_t>(a + b);
  }

  static constexpr uint8_t ease8InOut(uint8_t t) {
    return (t < 128U)
               ? static_cast<uint8_t>((static_cast<uint16_t>(t) * t) >> 7)
               : static_cast<uint8_t>(255U - ((static_cast<uint16_t>(255U - t) * (255U - t)) >> 7));
  }

  static constexpr uint8_t lerpChannel(uint8_t a, uint8_t b, uint8_t t) {
    return (b >= a)
               ? static_cast<uint8_t>(a + div255(static_cast<uint16_t>(b - a) * t))
               : static_cast<uint8_t>(a - div255(static_cast<uint16_t>(a - b) * t));
  }
};

// ============================================================================
// Palette colori predefiniti (classici + invernali blu/ghiaccio + rosso/oro)
// ============================================================================
namespace Colors {
  // Colori base esistenti
  constexpr RgbColor Red         (255,   0,   0);
  constexpr RgbColor White       (150, 150, 170);
  constexpr RgbColor Blue        (  0,   0, 255);
  constexpr RgbColor Green       (  0, 255,   0);
  constexpr RgbColor Yellow      (255, 255,   0);
  constexpr RgbColor Purple      (128,   0, 128);
  constexpr RgbColor Orange      (255, 165,   0);
  constexpr RgbColor Pink        (255, 192, 203);
  constexpr RgbColor Black       (  0,   0,   0);

  // Palette invernale (blu / ghiaccio / aurora)
  constexpr RgbColor NightBlue   (  0,  10,  42);
  constexpr RgbColor DeepBlue    (  0,  28, 140);
  constexpr RgbColor OceanBlue   (  0,  85, 210);
  constexpr RgbColor IceBlue     ( 40, 160, 255);
  constexpr RgbColor CyanIce     (  0, 200, 220);
  constexpr RgbColor IceWhite    (195, 225, 255);

  // Palette natalizia calda (rosso puro senza componente blu per evitare tinte rosa sui WS2812B)
  constexpr RgbColor DarkCrimson ( 55,   0,   0);
  constexpr RgbColor DeepRed     (110,   0,   0);
  constexpr RgbColor RubyRed     (245,   0,   0);
  constexpr RgbColor DeepOrange  (255,  52,   0);
  constexpr RgbColor EmberOrange (255,  90,   0);
  constexpr RgbColor FlameYellow (255, 195,   0);
  constexpr RgbColor WarmGold    (255, 150,   0);
  constexpr RgbColor HotWhite    (255, 240, 175);
  constexpr RgbColor WarmWhite   (220, 185, 130);
} // namespace Colors
