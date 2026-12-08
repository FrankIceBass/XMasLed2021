#pragma once

#include <Arduino.h>
#include "Color.hpp"
#include "LedStrip.hpp"

// ============================================================================
// Abstract Effect Interface (Strategy Pattern, fully non-blocking)
// ============================================================================
class IEffect {
public:
  virtual ~IEffect() = default;
  virtual const char* name() const = 0;
  virtual void reset(LedStrip& strip, uint32_t nowMs) = 0;
  virtual void update(LedStrip& strip, uint32_t nowMs) = 0;
};

// ============================================================================
// 0 - OffEffect
// ============================================================================
class OffEffect final : public IEffect {
public:
  const char* name() const override { return "Off"; }

  void reset(LedStrip& strip, uint32_t /*nowMs*/) override {
    strip.clear();
  }

  void update(LedStrip& /*strip*/, uint32_t /*nowMs*/) override {
    // Nothing to animate while off
  }
};

// ============================================================================
// Declarative Non-Blocking Sequence Engine (for XMas2020 & XMas2021)
// ============================================================================
enum class SequenceOp : uint8_t {
  FadeIn,          // colorA: target color, intervalMs: per-step delay (0..255)
  FadeOut,         // colorA: start color,  intervalMs: per-step delay (255..0, step -2)
  CrossFade,       // colorA -> colorB,     intervalMs: per-step delay (0..255)
  Hold,            // hold current frame for durationMs
  ProgressiveFill, // fill strip 0..N-1 with colorA, intervalMs per LED
  EvenThenOdd,     // set even LEDs then odd LEDs to colorA, intervalMs per LED
  SwapBlink,       // alternate (colorA/colorB) <-> (colorB/colorA), repeats times, intervalMs per half-cycle
  Clear            // turn strip off immediately
};

struct SequenceStep {
  SequenceOp op;
  RgbColor   colorA;
  RgbColor   colorB;
  uint16_t   intervalMs;
  uint16_t   param; // Hold: durationMs; SwapBlink: number of full A/B cycles
};

class SequenceEffect final : public IEffect {
public:
  SequenceEffect(const char* effectName, const SequenceStep* steps, uint8_t stepCount)
      : name_(effectName),
        steps_(steps),
        stepCount_(stepCount),
        stepIdx_(0),
        subStep_(0),
        lastTickMs_(0) {}

  const char* name() const override { return name_; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    stepIdx_ = 0;
    subStep_ = 0;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if (stepCount_ == 0) {
      return;
    }

    const SequenceStep& step = steps_[stepIdx_];
    const uint16_t waitMs = (step.op == SequenceOp::Hold) ? step.param : step.intervalMs;

    if (subStep_ > 0 && (nowMs - lastTickMs_) < waitMs) {
      return;
    }

    switch (step.op) {
      case SequenceOp::Clear:
        strip.clear();
        advanceStep(nowMs);
        break;

      case SequenceOp::Hold:
        if (subStep_ == 0) {
          subStep_ = 1;
          lastTickMs_ = nowMs;
        } else {
          advanceStep(nowMs);
        }
        break;

      case SequenceOp::FadeIn:
        strip.fill(step.colorA.scaled(static_cast<uint8_t>(subStep_)));
        lastTickMs_ = nowMs;
        if (subStep_ >= 255) {
          advanceStep(nowMs);
        } else {
          ++subStep_;
        }
        break;

      case SequenceOp::FadeOut: {
        const uint8_t level = (subStep_ * 2 >= 255) ? 0 : static_cast<uint8_t>(255 - subStep_ * 2);
        strip.fill(step.colorA.scaled(level));
        lastTickMs_ = nowMs;
        if (level == 0) {
          strip.clear();
          advanceStep(nowMs);
        } else {
          ++subStep_;
        }
        break;
      }

      case SequenceOp::CrossFade:
        strip.fill(RgbColor::lerp(step.colorA, step.colorB, static_cast<uint8_t>(subStep_)));
        lastTickMs_ = nowMs;
        if (subStep_ >= 255) {
          advanceStep(nowMs);
        } else {
          ++subStep_;
        }
        break;

      case SequenceOp::ProgressiveFill:
        if (subStep_ < strip.count()) {
          strip.setPixel(subStep_, step.colorA);
          ++subStep_;
          lastTickMs_ = nowMs;
        } else {
          advanceStep(nowMs);
        }
        break;

      case SequenceOp::EvenThenOdd: {
        const uint16_t count = strip.count();
        const uint16_t evenCount = (count + 1U) >> 1;
        if (subStep_ < evenCount) {
          strip.setPixel(subStep_ << 1, step.colorA);
          ++subStep_;
          lastTickMs_ = nowMs;
        } else if (subStep_ < count) {
          const uint16_t oddIdx = ((subStep_ - evenCount) << 1) + 1U;
          strip.setPixel(oddIdx, step.colorA);
          ++subStep_;
          lastTickMs_ = nowMs;
        } else {
          advanceStep(nowMs);
        }
        break;
      }

      case SequenceOp::SwapBlink: {
        const uint16_t totalHalves = step.param << 1;
        if (subStep_ < totalHalves) {
          if ((subStep_ & 1U) == 0U) {
            strip.fillAlternating(step.colorA, step.colorB);
          } else {
            strip.fillAlternating(step.colorB, step.colorA);
          }
          ++subStep_;
          lastTickMs_ = nowMs;
        } else {
          advanceStep(nowMs);
        }
        break;
      }
    }
  }

private:
  void advanceStep(uint32_t nowMs) {
    ++stepIdx_;
    if (stepIdx_ >= stepCount_) {
      stepIdx_ = 0;
    }
    subStep_ = 0;
    lastTickMs_ = nowMs;
    LOG_PRINTF("[Effect] %s -> step %u/%u\n", name_, stepIdx_, stepCount_);
  }

  const char*         name_;
  const SequenceStep* steps_;
  uint8_t             stepCount_;
  uint8_t             stepIdx_;
  uint16_t            subStep_;
  uint32_t            lastTickMs_;
};

// ============================================================================
// 3 - SuperCarEffect (KITT 3-LED red scanner, O(1) incremental pixel update)
// ============================================================================
class SuperCarEffect final : public IEffect {
public:
  explicit SuperCarEffect(uint16_t intervalMs = 40)
      : intervalMs_(intervalMs), pos_(0), forward_(true), initialized_(false), lastTickMs_(0) {}

  const char* name() const override { return "SuperCar"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    pos_ = 0;
    forward_ = true;
    initialized_ = false;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    const uint16_t count = strip.count();
    if (count < 3 || (nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    if (!initialized_) {
      strip.setPixel(0, Colors::Red);
      strip.setPixel(1, Colors::Red);
      strip.setPixel(2, Colors::Red);
      initialized_ = true;
      return;
    }

    const uint16_t maxPos = count - 3;
    if (forward_) {
      if (pos_ < maxPos) {
        strip.setPixel(pos_, Colors::Black);
        ++pos_;
        strip.setPixel(pos_ + 2, Colors::Red);
      }
      if (pos_ >= maxPos) {
        forward_ = false;
      }
    } else {
      if (pos_ > 0) {
        strip.setPixel(pos_ + 2, Colors::Black);
        --pos_;
        strip.setPixel(pos_, Colors::Red);
      }
      if (pos_ == 0) {
        forward_ = true;
      }
    }
  }

private:
  uint16_t intervalMs_;
  uint16_t pos_;
  bool     forward_;
  bool     initialized_;
  uint32_t lastTickMs_;
};

// ============================================================================
// 4 - ColorWipeEffect (progressive fill red, then progressive clear)
// ============================================================================
class ColorWipeEffect final : public IEffect {
public:
  explicit ColorWipeEffect(RgbColor color = Colors::Red, uint16_t intervalMs = 40)
      : color_(color), intervalMs_(intervalMs), pos_(0), filling_(true), lastTickMs_(0) {}

  const char* name() const override { return "Color Wipe"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    pos_ = 0;
    filling_ = true;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    strip.setPixel(pos_, filling_ ? color_ : Colors::Black);
    ++pos_;
    if (pos_ >= strip.count()) {
      pos_ = 0;
      filling_ = !filling_;
    }
  }

private:
  RgbColor color_;
  uint16_t intervalMs_;
  uint16_t pos_;
  bool     filling_;
  uint32_t lastTickMs_;
};

// ============================================================================
// 5 - OneByOneEffect (random wheel color one LED at a time, then clear)
// ============================================================================
class OneByOneEffect final : public IEffect {
public:
  explicit OneByOneEffect(uint16_t intervalMs = 40)
      : intervalMs_(intervalMs), pos_(0), filling_(true), lastTickMs_(0) {}

  const char* name() const override { return "One x One"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    pos_ = 0;
    filling_ = true;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const RgbColor c = filling_ ? RgbColor::fromWheel(static_cast<uint8_t>(random(0, 256)))
                                : Colors::Black;
    strip.setPixel(pos_, c);
    ++pos_;
    if (pos_ >= strip.count()) {
      pos_ = 0;
      filling_ = !filling_;
    }
  }

private:
  uint16_t intervalMs_;
  uint16_t pos_;
  bool     filling_;
  uint32_t lastTickMs_;
};

// ============================================================================
// 6 - CurtainEffect (symmetric fill & clear from both ends, bounds-safe)
// ============================================================================
class CurtainEffect final : public IEffect {
public:
  explicit CurtainEffect(uint16_t intervalMs = 40)
      : intervalMs_(intervalMs), pos_(0), filling_(true), lastTickMs_(0) {}

  const char* name() const override { return "Curtain"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    pos_ = 0;
    filling_ = true;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    const uint16_t count = strip.count();
    const uint16_t half = (count + 1U) >> 1;
    if (half == 0 || (nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t mirrorIdx = count - 1U - pos_;
    if (filling_) {
      strip.setPixel(pos_, RgbColor::fromWheel(static_cast<uint8_t>(random(0, 256))));
      strip.setPixel(mirrorIdx, RgbColor::fromWheel(static_cast<uint8_t>(random(0, 256))));
    } else {
      strip.setPixel(pos_, Colors::Black);
      strip.setPixel(mirrorIdx, Colors::Black);
    }

    ++pos_;
    if (pos_ >= half) {
      pos_ = 0;
      filling_ = !filling_;
    }
  }

private:
  uint16_t intervalMs_;
  uint16_t pos_;
  bool     filling_;
  uint32_t lastTickMs_;
};

// ============================================================================
// 7 - RainbowEffect & 8 - RainbowCycleEffect (fixed-point, zero inner-loop div)
// ============================================================================
class RainbowEffect final : public IEffect {
public:
  RainbowEffect(const char* effectName, bool spreadFullWheel, uint16_t intervalMs = 20)
      : name_(effectName),
        spreadFullWheel_(spreadFullWheel),
        intervalMs_(intervalMs),
        fixedStep_(256),
        wheelOffset_(0),
        lastTickMs_(0) {}

  const char* name() const override { return name_; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    const uint16_t count = strip.count();
    // Precompute 8.8 fixed-point step once (avoids 50 software divisions per frame)
    fixedStep_ = (spreadFullWheel_ && count > 0)
                     ? static_cast<uint16_t>((256UL << 8) / count)
                     : 256U;
    wheelOffset_ = 0;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    uint16_t acc = 0;
    for (uint16_t i = 0; i < count; ++i) {
      const uint8_t pos = static_cast<uint8_t>((acc >> 8) + wheelOffset_);
      strip.setPixel(i, RgbColor::fromWheel(pos));
      acc = static_cast<uint16_t>(acc + fixedStep_);
    }
    ++wheelOffset_;
  }

private:
  const char* name_;
  bool        spreadFullWheel_;
  uint16_t    intervalMs_;
  uint16_t    fixedStep_;
  uint8_t     wheelOffset_;
  uint32_t    lastTickMs_;
};

// ============================================================================
// 9 & 10 - TheaterChaseEffect (step-by-3, zero modulo divisions)
// ============================================================================
class TheaterChaseEffect final : public IEffect {
public:
  TheaterChaseEffect(const char* effectName, RgbColor color, uint16_t intervalMs = 60)
      : name_(effectName),
        color_(color),
        intervalMs_(intervalMs),
        phase_(0),
        prevPhase_(2),
        hasPrev_(false),
        lastTickMs_(0) {}

  const char* name() const override { return name_; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    phase_ = 0;
    prevPhase_ = 2;
    hasPrev_ = false;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    if (hasPrev_) {
      for (uint16_t i = prevPhase_; i < count; i += 3U) {
        strip.setPixel(i, Colors::Black);
      }
    }
    for (uint16_t i = phase_; i < count; i += 3U) {
      strip.setPixel(i, color_);
    }

    prevPhase_ = phase_;
    hasPrev_ = true;
    ++phase_;
    if (phase_ >= 3U) {
      phase_ = 0;
    }
  }

private:
  const char* name_;
  RgbColor    color_;
  uint16_t    intervalMs_;
  uint8_t     phase_;
  uint8_t     prevPhase_;
  bool        hasPrev_;
  uint32_t    lastTickMs_;
};

// ============================================================================
// 11 - TheaterChaseRainbowEffect (step-by-3, zero modulo divisions)
// ============================================================================
class TheaterChaseRainbowEffect final : public IEffect {
public:
  explicit TheaterChaseRainbowEffect(uint16_t intervalMs = 35)
      : intervalMs_(intervalMs),
        phase_(0),
        prevPhase_(2),
        hasPrev_(false),
        wheelOffset_(0),
        lastTickMs_(0) {}

  const char* name() const override { return "Theater Chase Rainbow"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    phase_ = 0;
    prevPhase_ = 2;
    hasPrev_ = false;
    wheelOffset_ = 0;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    if (hasPrev_) {
      for (uint16_t i = prevPhase_; i < count; i += 3U) {
        strip.setPixel(i, Colors::Black);
      }
    }
    for (uint16_t i = phase_; i < count; i += 3U) {
      strip.setPixel(i, RgbColor::fromWheel(static_cast<uint8_t>(i + wheelOffset_)));
    }

    prevPhase_ = phase_;
    hasPrev_ = true;
    ++phase_;
    if (phase_ >= 3U) {
      phase_ = 0;
      ++wheelOffset_;
    }
  }

private:
  uint16_t intervalMs_;
  uint8_t  phase_;
  uint8_t  prevPhase_;
  bool     hasPrev_;
  uint8_t  wheelOffset_;
  uint32_t lastTickMs_;
};

// ============================================================================
// 12 & 15 - TwinklePaletteEffect (ispirato a TwinkleFox di FastLED)
//
// Ogni LED oscilla in modo indipendente e morbido tra un colore di sfondo
// soffuso e uno dei 4 colori della palette, usando un generatore deterministico
// per LED (0 byte di array RAM) e onda wave8() senza float ne' divisioni.
// Usato per:
// - #12 "Ice Twinkle" (blu notte, blu oceano, azzurro ghiaccio, bianco neve)
// - #15 "Ruby & Gold Twinkle" (rosso rubino, rosso, oro caldo, bianco caldo)
// ============================================================================
class TwinklePaletteEffect final : public IEffect {
public:
  TwinklePaletteEffect(const char* effectName,
                       RgbColor bgColor,
                       RgbColor c0, RgbColor c1, RgbColor c2, RgbColor c3,
                       uint16_t intervalMs = 30)
      : name_(effectName),
        bgColor_(bgColor),
        palette_{ c0, c1, c2, c3 },
        intervalMs_(intervalMs),
        clock_(0),
        lastTickMs_(0) {}

  const char* name() const override { return name_; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    clock_ = 0;
    lastTickMs_ = nowMs;
    strip.fill(bgColor_);
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    uint16_t prng = 0x5A3CU; // Seme deterministico per assegnare fase/velocita' fisse a ogni LED

    for (uint16_t i = 0; i < count; ++i) {
      // Passo LCG veloce (solo moltiplicazione e somma, 0 divisioni)
      prng = static_cast<uint16_t>(prng * 2053U + 13849U);
      const uint8_t phaseOffset = static_cast<uint8_t>(prng >> 8);
      const uint8_t speed       = static_cast<uint8_t>((prng & 0x03U) + 1U); // 1..4
      const uint8_t colorIdx    = static_cast<uint8_t>((prng >> 2) & 0x03U); // 0..3

      const uint8_t phase = static_cast<uint8_t>(phaseOffset + ((clock_ * speed) >> 1));
      const uint8_t level = RgbColor::wave8(phase);

      // Applica un leggero contrasto (level^2 >> 8) per rendere i lampi piu' brillanti
      const uint8_t twinkle = static_cast<uint8_t>((static_cast<uint16_t>(level) * level) >> 8);
      strip.setPixel(i, RgbColor::lerp(bgColor_, palette_[colorIdx], twinkle));
    }

    clock_ = static_cast<uint16_t>(clock_ + 2U);
  }

private:
  const char* name_;
  RgbColor    bgColor_;
  RgbColor    palette_[4];
  uint16_t    intervalMs_;
  uint16_t    clock_;
  uint32_t    lastTickMs_;
};

// ============================================================================
// 13 - AuroraWaveEffect (onde lente stile Pacifica / Aurora Polare)
//
// Sovrappone tre onde d'interferenza lente lungo la ghirlanda con velocita'
// e direzioni diverse, sfumando tra blu profondo, oceano, ciano e bianco ghiaccio.
// Zero array RAM, zero float, zero divisioni.
// ============================================================================
class AuroraWaveEffect final : public IEffect {
public:
  explicit AuroraWaveEffect(uint16_t intervalMs = 30)
      : intervalMs_(intervalMs),
        phase1_(0),
        phase2_(64),
        phase3_(140),
        lastTickMs_(0) {}

  const char* name() const override { return "Aurora Polare"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    phase1_ = 0;
    phase2_ = 64;
    phase3_ = 140;
    lastTickMs_ = nowMs;
    strip.fill(Colors::NightBlue);
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    for (uint16_t i = 0; i < count; ++i) {
      const uint8_t w1 = RgbColor::wave8(static_cast<uint8_t>(phase1_ + i * 7U));
      const uint8_t w2 = RgbColor::wave8(static_cast<uint8_t>(phase2_ - i * 11U));
      const uint8_t w3 = RgbColor::wave8(static_cast<uint8_t>(phase3_ + i * 5U));

      // Onda principale blu notte -> blu oceano -> ciano ghiaccio
      RgbColor c = RgbColor::lerp(Colors::NightBlue, Colors::OceanBlue, w1);
      c = RgbColor::lerp(c, Colors::CyanIce, static_cast<uint8_t>(w2 >> 1));

      // Riflessi bianco ghiaccio solo sulle creste dove w1 e w3 coincidono
      const uint8_t crest = static_cast<uint8_t>((static_cast<uint16_t>(w1) * w3) >> 8);
      if (crest > 150U) {
        const uint8_t highlight = static_cast<uint8_t>((crest - 150U) << 1);
        c = RgbColor::lerp(c, Colors::IceWhite, highlight);
      }

      strip.setPixel(i, c);
    }

    phase1_ = static_cast<uint8_t>(phase1_ + 2U);
    phase2_ = static_cast<uint8_t>(phase2_ + 1U);
    phase3_ = static_cast<uint8_t>(phase3_ - 1U);
  }

private:
  uint16_t intervalMs_;
  uint8_t  phase1_;
  uint8_t  phase2_;
  uint8_t  phase3_;
  uint32_t lastTickMs_;
};

// ============================================================================
// 14 - SnowSparkleEffect (sfondo blu notte + lampi di neve che sfumano)
//
// Mantiene uno sfondo blu invernale molto riposante e accende fino a 6
// scintille bianco-ghiaccio simultanee che decadono dolcemente sul blu.
// ============================================================================
class SnowSparkleEffect final : public IEffect {
public:
  explicit SnowSparkleEffect(uint16_t intervalMs = 30)
      : intervalMs_(intervalMs), lastTickMs_(0) {
    clearSparkles();
  }

  const char* name() const override { return "Snow Sparkle"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    clearSparkles();
    lastTickMs_ = nowMs;
    strip.fill(Colors::NightBlue);
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    if (count == 0) {
      return;
    }

    // Aggiorna le scintille attive (decadimento morbido verso NightBlue)
    for (uint8_t s = 0; s < kMaxSparkles; ++s) {
      if (sparkles_[s].brightness == 0) {
        continue;
      }
      if (sparkles_[s].brightness <= kDecayStep) {
        sparkles_[s].brightness = 0;
        strip.setPixel(sparkles_[s].led, Colors::NightBlue);
      } else {
        sparkles_[s].brightness = static_cast<uint8_t>(sparkles_[s].brightness - kDecayStep);
        strip.setPixel(sparkles_[s].led,
                       RgbColor::lerp(Colors::NightBlue, Colors::IceWhite, sparkles_[s].brightness));
      }
    }

    // Genera occasionalmente una nuova scintilla di neve in uno slot libero
    if (random(0, 100) < 28) {
      for (uint8_t s = 0; s < kMaxSparkles; ++s) {
        if (sparkles_[s].brightness == 0) {
          sparkles_[s].led = static_cast<uint8_t>(random(0, count));
          sparkles_[s].brightness = 255;
          strip.setPixel(sparkles_[s].led, Colors::IceWhite);
          break;
        }
      }
    }
  }

private:
  struct Sparkle {
    uint8_t led;
    uint8_t brightness;
  };

  static constexpr uint8_t kMaxSparkles = 6;
  static constexpr uint8_t kDecayStep   = 11;

  void clearSparkles() {
    for (uint8_t s = 0; s < kMaxSparkles; ++s) {
      sparkles_[s].led = 0;
      sparkles_[s].brightness = 0;
    }
  }

  uint16_t intervalMs_;
  Sparkle  sparkles_[kMaxSparkles];
  uint32_t lastTickMs_;
};

// ============================================================================
// 16 - CandyCaneEffect (bastoncino di zucchero scorrevole con bordi morbidi)
//
// Fasce alternate di rosso rubino e bianco caldo larghe 4 LED (potenza di 2 ->
// zero divisioni) con avanzamento sub-pixel a 16 step per uno scorrimento
// continuo e vellutato lungo la ghirlanda.
// ============================================================================
class CandyCaneEffect final : public IEffect {
public:
  explicit CandyCaneEffect(uint16_t intervalMs = 35)
      : intervalMs_(intervalMs), subPos_(0), lastTickMs_(0) {}

  const char* name() const override { return "Candy Cane"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    subPos_ = 0;
    lastTickMs_ = nowMs;
    strip.clear();
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    // Ogni fascia e' larga 4 LED = 64 unita' sub-pixel; periodo completo = 128
    for (uint16_t i = 0; i < count; ++i) {
      // Fase 0..255 su un ciclo completo di 8 LED (rosso + bianco caldo)
      const uint8_t phase = static_cast<uint8_t>(((i << 5) + subPos_) & 0xFFU);
      const uint8_t blend = RgbColor::wave8(phase);
      // Curva leggermente piu' netta per mantenere le strisce ben definite ma morbide
      const uint8_t crisp = (blend < 64U)
                                ? 0U
                                : (blend > 191U)
                                      ? 255U
                                      : static_cast<uint8_t>((blend - 64U) << 1);
      strip.setPixel(i, RgbColor::lerp(Colors::RubyRed, Colors::WarmWhite, crisp));
    }

    subPos_ = static_cast<uint8_t>(subPos_ + 3U);
  }

private:
  uint16_t intervalMs_;
  uint8_t  subPos_;
  uint32_t lastTickMs_;
};

// ============================================================================
// 17 - FireplaceEffect (fiamme e braci realistiche: rosso -> arancio -> giallo -> bianco)
//
// Progettato per evitare qualsiasi dominante rosa sui LED WS2812B:
// la componente blu resta rigorosamente a 0 dal rosso scuro fino al giallo
// fiamma, e sale solo sulle punte incandescenti (heat >= 224) per simulare
// il bagliore bianco della fiamma viva.
// ============================================================================
class FireplaceEffect final : public IEffect {
public:
  explicit FireplaceEffect(uint16_t intervalMs = 38)
      : intervalMs_(intervalMs), lastTickMs_(0) {
    memset(heat_, 70, sizeof(heat_));
  }

  const char* name() const override { return "Fireplace"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    memset(heat_, 75, sizeof(heat_));
    lastTickMs_ = nowMs;
    strip.fill(Colors::DarkCrimson);
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = (strip.count() < Config::Led::kCount) ? strip.count() : Config::Led::kCount;
    if (count < 3) {
      return;
    }

    // 1. Raffreddamento graduale verso un letto di braci rosso carico (minimo 45)
    for (uint16_t i = 0; i < count; ++i) {
      const uint8_t cool = static_cast<uint8_t>(random(2, 16));
      heat_[i] = (heat_[i] > static_cast<uint8_t>(45U + cool))
                     ? static_cast<uint8_t>(heat_[i] - cool)
                     : 45U;
    }

    // 2. Diffusione morbida tra LED adiacenti: (h[i-1] + 2*h[i] + h[i+1]) >> 2
    uint8_t prev = heat_[0];
    for (uint16_t i = 1; i + 1 < count; ++i) {
      const uint8_t curr = heat_[i];
      heat_[i] = static_cast<uint8_t>((static_cast<uint16_t>(prev) + (curr << 1) + heat_[i + 1]) >> 2);
      prev = curr;
    }

    // 3. Lingue di fiamma: alcuni LED salgono rapidamente da rosso -> arancio -> giallo -> bianco
    if (random(0, 100) < 62) {
      const uint16_t idx = static_cast<uint16_t>(random(0, count));
      // 25% di probabilita' di picco incandescente (giallo -> bianco), 75% arancione/giallo
      const uint8_t target = (random(0, 4) == 0)
                                 ? static_cast<uint8_t>(random(225, 256))
                                 : static_cast<uint8_t>(random(155, 224));
      if (target > heat_[idx]) {
        heat_[idx] = target;
      }
      // Propaga calore ai vicini immediati per creare una lingua di fiamma naturale
      if (idx > 0 && heat_[idx - 1] < 160U) {
        heat_[idx - 1] = static_cast<uint8_t>(heat_[idx - 1] + 40U);
      }
      if (idx + 1 < count && heat_[idx + 1] < 160U) {
        heat_[idx + 1] = static_cast<uint8_t>(heat_[idx + 1] + 40U);
      }
    }

    // 4. Mappatura temperatura -> rosso puro -> arancio carico -> giallo -> punta bianca
    for (uint16_t i = 0; i < count; ++i) {
      strip.setPixel(i, heatToColor(heat_[i]));
    }
  }

private:
  // Curva termica senza divisioni (soglie potenze di 2) e senza componente blu sotto 224
  static RgbColor heatToColor(uint8_t h) {
    if (h < 128U) {
      // 0..127: Brace rosso scuro -> rosso puro saturo (B=0, G=0)
      return RgbColor::lerp(Colors::DarkCrimson, Colors::Red, static_cast<uint8_t>(h << 1));
    }
    if (h < 192U) {
      // 128..191: Rosso puro -> arancione carico (B=0)
      return RgbColor::lerp(Colors::Red, Colors::DeepOrange, static_cast<uint8_t>((h - 128U) << 2));
    }
    if (h < 224U) {
      // 192..223: Arancione carico -> giallo fiamma (B=0)
      return RgbColor::lerp(Colors::DeepOrange, Colors::FlameYellow, static_cast<uint8_t>((h - 192U) << 3));
    }
    // 224..255: Punta fiamma: giallo -> bianco caldo incandescente
    return RgbColor::lerp(Colors::FlameYellow, Colors::HotWhite, static_cast<uint8_t>((h - 224U) << 3));
  }

  uint16_t intervalMs_;
  uint8_t  heat_[Config::Led::kCount];
  uint32_t lastTickMs_;
};

// ============================================================================
// 18 - FrostAndBerryEffect (comete incrociate Blu Ghiaccio & Rosso Rubino)
//
// Unisce le due palette preferite su sfondo blu notte soffuso: una cometa
// rosso rubino e una azzurro ghiaccio scorrono in direzioni opposte con scie
// sfumate, fondendosi con somma saturata quando si incrociano.
// ============================================================================
class FrostAndBerryEffect final : public IEffect {
public:
  explicit FrostAndBerryEffect(uint16_t intervalMs = 28)
      : intervalMs_(intervalMs),
        redPos_(0),
        bluePos_(0),
        lastTickMs_(0) {}

  const char* name() const override { return "Frost & Berry"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    redPos_ = 0;
    bluePos_ = static_cast<uint16_t>(strip.count() > 0 ? ((strip.count() - 1U) << 3) : 0);
    lastTickMs_ = nowMs;
    strip.fill(Colors::NightBlue);
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    if (count == 0) {
      return;
    }
    const uint16_t maxFixed = static_cast<uint16_t>(count << 3); // Coordinate fisse 1/8 di LED

    // Disegna sfondo blu notte + contributo additivo delle due comete con scia
    for (uint16_t i = 0; i < count; ++i) {
      const uint16_t px = static_cast<uint16_t>(i << 3);
      RgbColor c = Colors::NightBlue;

      // Distanza dietro la cometa rossa (che avanza verso indici crescenti)
      const uint16_t distRed = (redPos_ >= px) ? (redPos_ - px) : (maxFixed + redPos_ - px);
      if (distRed < kTailFixed) {
        const uint8_t tail = static_cast<uint8_t>(255U - ((distRed * 255U) >> kTailShift));
        const uint8_t glow = static_cast<uint8_t>((static_cast<uint16_t>(tail) * tail) >> 8);
        c = RgbColor::addSaturated(c, Colors::RubyRed.scaled(glow));
      }

      // Distanza dietro la cometa blu ghiaccio (che avanza verso indici decrescenti)
      const uint16_t distBlue = (px >= bluePos_) ? (px - bluePos_) : (maxFixed + px - bluePos_);
      if (distBlue < kTailFixed) {
        const uint8_t tail = static_cast<uint8_t>(255U - ((distBlue * 255U) >> kTailShift));
        const uint8_t glow = static_cast<uint8_t>((static_cast<uint16_t>(tail) * tail) >> 8);
        c = RgbColor::addSaturated(c, Colors::IceBlue.scaled(glow));
      }

      strip.setPixel(i, c);
    }

    // Avanzamento sub-pixel con wrap ciclico senza divisioni
    redPos_ = static_cast<uint16_t>(redPos_ + 2U);
    if (redPos_ >= maxFixed) {
      redPos_ = static_cast<uint16_t>(redPos_ - maxFixed);
    }

    if (bluePos_ < 2U) {
      bluePos_ = static_cast<uint16_t>(maxFixed + bluePos_ - 2U);
    } else {
      bluePos_ = static_cast<uint16_t>(bluePos_ - 2U);
    }
  }

private:
  // Scia lunga 8 LED = 64 unita' sub-pixel (potenza di 2 -> shift di 6 bit)
  static constexpr uint16_t kTailFixed = 64;
  static constexpr uint8_t  kTailShift = 6;

  uint16_t intervalMs_;
  uint16_t redPos_;
  uint16_t bluePos_;
  uint32_t lastTickMs_;
};

// ============================================================================
// 19 - ChristmasRedEffect ("Rosso Natale" — onde ad alto contrasto in rosso puro)
//
// Esalta il rosso natalizio puro (G = 0, B = 0, zero tinte rosa) con onde
// scorrevoli ben marcate lungo la ghirlanda. Applica una curva gamma quadratica
// ((v * v) >> 8) nell'intervallo 12..255 cosi' la differenza tra le valli rosso
// cupo vellutato e le creste rosso pieno (255) risulti nettissima all'occhio.
// ============================================================================
class ChristmasRedEffect final : public IEffect {
public:
  explicit ChristmasRedEffect(uint16_t intervalMs = 30)
      : intervalMs_(intervalMs),
        wavePhaseA_(0),
        wavePhaseB_(90),
        lastTickMs_(0) {}

  const char* name() const override { return "Rosso Natale"; }

  void reset(LedStrip& strip, uint32_t nowMs) override {
    wavePhaseA_ = 0;
    wavePhaseB_ = 90;
    lastTickMs_ = nowMs;
    strip.fill(RgbColor(20, 0, 0));
  }

  void update(LedStrip& strip, uint32_t nowMs) override {
    if ((nowMs - lastTickMs_) < intervalMs_) {
      return;
    }
    lastTickMs_ = nowMs;

    const uint16_t count = strip.count();
    for (uint16_t i = 0; i < count; ++i) {
      // Onda principale ben definita (~16 LED per cresta -> ~3 onde visibili su 50 LED)
      const uint8_t wMain = RgbColor::wave8(static_cast<uint8_t>(wavePhaseA_ + i * 16U));
      // Seconda onda lenta che modula l'ampiezza delle creste senza appiattire le valli
      const uint8_t wMod  = RgbColor::wave8(static_cast<uint8_t>(wavePhaseB_ - i * 7U));
      const uint8_t amp   = static_cast<uint8_t>(160U + ((static_cast<uint16_t>(wMod) * 95U) >> 8));
      const uint8_t raw   = static_cast<uint8_t>((static_cast<uint16_t>(wMain) * amp) >> 8);

      // Correzione gamma quadratica per contrasto netto tra valli (12) e creste (255)
      const uint8_t gamma    = static_cast<uint8_t>((static_cast<uint16_t>(raw) * raw) >> 8);
      const uint8_t redLevel = static_cast<uint8_t>(12U + ((static_cast<uint16_t>(gamma) * 243U) >> 8));
      strip.setPixel(i, RgbColor(redLevel, 0, 0));
    }

    wavePhaseA_ = static_cast<uint8_t>(wavePhaseA_ + 3U);
    wavePhaseB_ = static_cast<uint8_t>(wavePhaseB_ - 1U);
  }

private:
  uint16_t intervalMs_;
  uint8_t  wavePhaseA_;
  uint8_t  wavePhaseB_;
  uint32_t lastTickMs_;
};

// ============================================================================
// Declarative Sequence Tables for XMas 2020 & XMas 2021
// ============================================================================
namespace EffectSequences {

  static constexpr SequenceStep kXMas2020[] = {
    { SequenceOp::Clear,           Colors::Black, Colors::Black,   0,    0 },
    { SequenceOp::FadeIn,          Colors::Blue,  Colors::Black,  40,    0 },
    { SequenceOp::Hold,            Colors::Black, Colors::Black,   0, 6000 },
    { SequenceOp::EvenThenOdd,     Colors::White, Colors::Black,  40,    0 },
    { SequenceOp::Hold,            Colors::Black, Colors::Black,   0, 6000 },
    { SequenceOp::SwapBlink,       Colors::White, Colors::Blue,  500,   16 },
    { SequenceOp::ProgressiveFill, Colors::White, Colors::Black,  40,    0 },
    { SequenceOp::CrossFade,       Colors::White, Colors::Blue,   40,    0 },
    { SequenceOp::Hold,            Colors::Black, Colors::Black,   0, 4000 },
    { SequenceOp::FadeOut,         Colors::Blue,  Colors::Black,  40,    0 },
    { SequenceOp::Hold,            Colors::Black, Colors::Black,   0, 3000 },
  };

  static constexpr SequenceStep kXMas2021[] = {
    { SequenceOp::Clear,           Colors::Black,  Colors::Black,   0,    0 },
    { SequenceOp::FadeIn,          Colors::Red,    Colors::Black,  40,    0 },
    { SequenceOp::Hold,            Colors::Black,  Colors::Black,   0, 4000 },
    { SequenceOp::CrossFade,       Colors::Red,    Colors::Purple, 40,    0 },
    { SequenceOp::Hold,            Colors::Black,  Colors::Black,   0, 4000 },
    { SequenceOp::EvenThenOdd,     Colors::White,  Colors::Black,  40,    0 },
    { SequenceOp::Hold,            Colors::Black,  Colors::Black,   0, 4000 },
    { SequenceOp::CrossFade,       Colors::White,  Colors::Red,    40,    0 },
    { SequenceOp::Hold,            Colors::Black,  Colors::Black,   0, 4000 },
    { SequenceOp::SwapBlink,       Colors::Red,    Colors::Purple,200,   16 },
    { SequenceOp::ProgressiveFill, Colors::Red,    Colors::Black,  40,    0 },
    { SequenceOp::CrossFade,       Colors::Red,    Colors::White,  40,    0 },
    { SequenceOp::Hold,            Colors::Black,  Colors::Black,   0, 4000 },
    { SequenceOp::FadeOut,         Colors::White,  Colors::Black,  40,    0 },
    { SequenceOp::Hold,            Colors::Black,  Colors::Black,   0, 3000 },
  };

} // namespace EffectSequences

// ============================================================================
// EffectController (possiede staticamente tutti i 20 effetti, zero allocazioni heap)
// ============================================================================
class EffectController {
public:
  static constexpr uint8_t kEffectCount = 20;

  explicit EffectController(LedStrip& strip)
      : strip_(strip),
        currentId_(Config::Led::kDefaultEffectId),
        xmas2020_("XMas 2020", EffectSequences::kXMas2020,
                  sizeof(EffectSequences::kXMas2020) / sizeof(SequenceStep)),
        xmas2021_("XMas 2021", EffectSequences::kXMas2021,
                  sizeof(EffectSequences::kXMas2021) / sizeof(SequenceStep)),
        superCar_(40),
        colorWipe_(Colors::Red, 40),
        oneByOne_(40),
        curtain_(40),
        rainbow_("Rainbow", false, 20),
        rainbowCycle_("Rainbow Cycle", true, 20),
        theaterGreen_("Theater Chase Green", Colors::Green, 60),
        theaterRed_("Theater Chase Red", Colors::Red, 60),
        theaterRainbow_(35),
        iceTwinkle_("Ice Twinkle", Colors::NightBlue,
                    Colors::DeepBlue, Colors::OceanBlue, Colors::IceBlue, Colors::IceWhite, 30),
        auroraWave_(30),
        snowSparkle_(30),
        rubyGoldTwinkle_("Ruby & Gold Twinkle", Colors::DarkCrimson,
                         Colors::RubyRed, Colors::Red, Colors::WarmGold, Colors::WarmWhite, 30),
        candyCane_(35),
        fireplace_(38),
        frostAndBerry_(28),
        christmasRed_(30),
        effects_{
          &off_,
          &xmas2020_,
          &xmas2021_,
          &superCar_,
          &colorWipe_,
          &oneByOne_,
          &curtain_,
          &rainbow_,
          &rainbowCycle_,
          &theaterGreen_,
          &theaterRed_,
          &theaterRainbow_,
          &iceTwinkle_,
          &auroraWave_,
          &snowSparkle_,
          &rubyGoldTwinkle_,
          &candyCane_,
          &fireplace_,
          &frostAndBerry_,
          &christmasRed_
        } {}

  void begin(uint32_t nowMs) {
    setEffect(Config::Led::kDefaultEffectId, nowMs);
  }

  bool setEffect(uint8_t effectId, uint32_t nowMs) {
    if (effectId >= kEffectCount) {
      return false;
    }
    currentId_ = effectId;
    effects_[currentId_]->reset(strip_, nowMs);
    strip_.forceShow(nowMs);
    LOG_PRINTF("[Effect] Active #%u: %s\n", currentId_, effects_[currentId_]->name());
    return true;
  }

  uint8_t currentEffectId() const {
    return currentId_;
  }

  const char* currentEffectName() const {
    return effects_[currentId_]->name();
  }

  // Restituisce il nome dell'effetto dato il suo ID (o stringa vuota se fuori range)
  const char* effectName(uint8_t effectId) const {
    return (effectId < kEffectCount) ? effects_[effectId]->name() : "";
  }

  constexpr uint8_t effectCount() const {
    return kEffectCount;
  }

  void update(uint32_t nowMs) {
    effects_[currentId_]->update(strip_, nowMs);
    strip_.flush(nowMs);
  }

private:
  LedStrip&                 strip_;
  uint8_t                   currentId_;

  OffEffect                 off_;
  SequenceEffect            xmas2020_;
  SequenceEffect            xmas2021_;
  SuperCarEffect            superCar_;
  ColorWipeEffect           colorWipe_;
  OneByOneEffect            oneByOne_;
  CurtainEffect             curtain_;
  RainbowEffect             rainbow_;
  RainbowEffect             rainbowCycle_;
  TheaterChaseEffect        theaterGreen_;
  TheaterChaseEffect        theaterRed_;
  TheaterChaseRainbowEffect theaterRainbow_;
  TwinklePaletteEffect      iceTwinkle_;
  AuroraWaveEffect          auroraWave_;
  SnowSparkleEffect         snowSparkle_;
  TwinklePaletteEffect      rubyGoldTwinkle_;
  CandyCaneEffect           candyCane_;
  FireplaceEffect           fireplace_;
  FrostAndBerryEffect       frostAndBerry_;
  ChristmasRedEffect        christmasRed_;

  IEffect*                  effects_[kEffectCount];
};
