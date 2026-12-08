#pragma once

#include <Arduino.h>
#include <EEPROM.h>
#include "Configuration.hpp"
#include "TimeManager.hpp"
#include "Effects.hpp"
#include "PowerManager.hpp"

// ============================================================================
// Struttura dati persistente per la programmazione oraria (salvata in EEPROM)
// Include magic number, versione e checksum per rilevare flash vuota o corrotta
// ============================================================================
struct ScheduleConfig {
  uint32_t magic;
  uint8_t  version;
  uint8_t  enabled;     // 0 = disabilitata, 1 = abilitata
  uint8_t  startHour;   // 0..23
  uint8_t  startMinute; // 0..59
  uint8_t  endHour;     // 0..23
  uint8_t  endMinute;   // 0..59
  uint8_t  effectId;    // 1..(kEffectCount - 1)
  uint8_t  checksum;
};

// ============================================================================
// Gestore della fascia oraria di accensione/spegnimento automatico
//
// - Supporta fasce giornaliere (es. 17:00 -> 23:30) e a cavallo della
//   mezzanotte (es. 18:00 -> 01:00).
// - Rispetta eventuali comandi manuali dell'utente (manual override) fino al
//   successivo cambio di fascia oraria, evitando conflitti con la pagina web.
// - Scrive in EEPROM solo quando la configurazione viene modificata davvero.
// ============================================================================
class ScheduleManager {
public:
  ScheduleManager()
      : config_(makeDefaultConfig()),
        lastCheckMs_(0),
        hasWindowState_(false),
        lastInWindow_(false),
        manualOverride_(false) {}

  // Inizializza l'area EEPROM emulata e carica la configurazione salvata
  void begin(uint8_t effectCount) {
    EEPROM.begin(Config::Schedule::kEepromSize);

    ScheduleConfig stored{};
    EEPROM.get(0, stored);

    if (isValid(stored, effectCount)) {
      config_ = stored;
      LOG_PRINTF("[Schedule] Caricata da EEPROM: enabled=%u %02u:%02u-%02u:%02u effect=%u\n",
                 config_.enabled, config_.startHour, config_.startMinute,
                 config_.endHour, config_.endMinute, config_.effectId);
    } else {
      config_ = makeDefaultConfig();
      LOG_PRINTLN(F("[Schedule] Nessuna configurazione valida in EEPROM, uso default (17:00-23:30, OFF)"));
    }
  }

  const ScheduleConfig& config() const {
    return config_;
  }

  // Aggiorna la programmazione oraria dalla pagina web e salva in EEPROM
  bool updateConfig(bool enabled,
                    uint8_t startHour, uint8_t startMinute,
                    uint8_t endHour, uint8_t endMinute,
                    uint8_t effectId,
                    uint8_t effectCount) {
    if (startHour >= 24 || startMinute >= 60 ||
        endHour >= 24 || endMinute >= 60 ||
        effectId == 0 || effectId >= effectCount) {
      return false;
    }

    ScheduleConfig next = makeDefaultConfig();
    next.enabled     = enabled ? 1U : 0U;
    next.startHour   = startHour;
    next.startMinute = startMinute;
    next.endHour     = endHour;
    next.endMinute   = endMinute;
    next.effectId    = effectId;
    next.checksum    = computeChecksum(next);

    const bool changed = (memcmp(&config_, &next, sizeof(ScheduleConfig)) != 0);
    config_ = next;

    // Resetta stato finestra e override così la nuova fascia viene applicata subito
    hasWindowState_ = false;
    manualOverride_ = false;

    if (changed) {
      EEPROM.put(0, config_);
      EEPROM.commit();
      LOG_PRINTF("[Schedule] Salvata in EEPROM: enabled=%u %02u:%02u-%02u:%02u effect=%u\n",
                 config_.enabled, config_.startHour, config_.startMinute,
                 config_.endHour, config_.endMinute, config_.effectId);
    }
    return true;
  }

  // Chiamato quando l'utente cambia manualmente effetto dalla pagina web:
  // sospende l'automazione fino alla prossima transizione di fascia oraria
  void notifyManualOverride() {
    manualOverride_ = true;
  }

  bool isManualOverride() const {
    return manualOverride_;
  }

  // Verifica se il minuto del giorno corrente rientra nella fascia configurata
  bool isWithinWindow(uint16_t minuteOfDay) const {
    const uint16_t startMin = static_cast<uint16_t>(config_.startHour * 60U + config_.startMinute);
    const uint16_t endMin   = static_cast<uint16_t>(config_.endHour * 60U + config_.endMinute);

    if (startMin == endMin) {
      return false;
    }
    if (startMin < endMin) {
      // Fascia nella stessa giornata (es. 17:00 -> 23:30)
      return (minuteOfDay >= startMin) && (minuteOfDay < endMin);
    }
    // Fascia a cavallo della mezzanotte (es. 18:00 -> 01:00)
    return (minuteOfDay >= startMin) || (minuteOfDay < endMin);
  }

  // Controlla la fascia oraria una volta al secondo (impatto CPU trascurabile)
  void update(uint32_t nowMs,
              const TimeManager& timeMgr,
              EffectController& effects,
              PowerManager& power) {
    if (!config_.enabled) {
      hasWindowState_ = false;
      return;
    }

    if ((nowMs - lastCheckMs_) < kCheckIntervalMs) {
      return;
    }
    lastCheckMs_ = nowMs;

    uint16_t minuteOfDay = 0;
    if (!timeMgr.currentMinuteOfDay(minuteOfDay)) {
      return; // In attesa della sincronizzazione NTP
    }

    const bool inWindow = isWithinWindow(minuteOfDay);

    if (!hasWindowState_) {
      // Prima valutazione dopo avvio/salvataggio: applica stato coerente alla fascia
      hasWindowState_ = true;
      lastInWindow_ = inWindow;
      if (!manualOverride_) {
        applyWindowState(inWindow, nowMs, effects, power);
      }
      return;
    }

    if (inWindow != lastInWindow_) {
      // Transizione di fascia (es. scattate le 17:00 o le 23:30): ripristina automazione
      lastInWindow_ = inWindow;
      manualOverride_ = false;
      applyWindowState(inWindow, nowMs, effects, power);
    }
  }

private:
  static constexpr uint32_t kMagic           = 0x584D4153UL; // "XMAS"
  static constexpr uint8_t  kVersion         = 1;
  static constexpr uint32_t kCheckIntervalMs = 1000;

  void applyWindowState(bool inWindow,
                        uint32_t nowMs,
                        EffectController& effects,
                        PowerManager& power) {
    if (inWindow) {
      LOG_PRINTF("[Schedule] Fascia attiva -> accensione effetto #%u\n", config_.effectId);
      power.notifyActivity(nowMs);
      effects.setEffect(config_.effectId, nowMs);
    } else {
      LOG_PRINTLN(F("[Schedule] Fuori fascia -> spegnimento LED"));
      effects.setEffect(0, nowMs);
    }
  }

  static ScheduleConfig makeDefaultConfig() {
    ScheduleConfig cfg{};
    cfg.magic       = kMagic;
    cfg.version     = kVersion;
    cfg.enabled     = Config::Schedule::kDefaultEnabled ? 1U : 0U;
    cfg.startHour   = Config::Schedule::kDefaultStartHour;
    cfg.startMinute = Config::Schedule::kDefaultStartMinute;
    cfg.endHour     = Config::Schedule::kDefaultEndHour;
    cfg.endMinute   = Config::Schedule::kDefaultEndMinute;
    cfg.effectId    = Config::Schedule::kDefaultEffectId;
    cfg.checksum    = computeChecksum(cfg);
    return cfg;
  }

  static uint8_t computeChecksum(const ScheduleConfig& cfg) {
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&cfg);
    uint8_t sum = 0xA5;
    for (size_t i = 0; i < sizeof(ScheduleConfig) - 1; ++i) {
      sum = static_cast<uint8_t>(sum ^ bytes[i]);
    }
    return sum;
  }

  static bool isValid(const ScheduleConfig& cfg, uint8_t effectCount) {
    return cfg.magic == kMagic &&
           cfg.version == kVersion &&
           cfg.checksum == computeChecksum(cfg) &&
           cfg.enabled <= 1U &&
           cfg.startHour < 24U &&
           cfg.startMinute < 60U &&
           cfg.endHour < 24U &&
           cfg.endMinute < 60U &&
           cfg.effectId >= 1U &&
           cfg.effectId < effectCount;
  }

  ScheduleConfig config_;
  uint32_t       lastCheckMs_;
  bool           hasWindowState_;
  bool           lastInWindow_;
  bool           manualOverride_;
};
