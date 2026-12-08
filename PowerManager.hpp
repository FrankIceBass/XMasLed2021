#pragma once

#include <ESP8266WiFi.h>
#include "Configuration.hpp"

// ============================================================================
// Gestore del risparmio energetico (Automatic Light Sleep su ESP8266)
//
// Funzionamento senza alcuna modifica hardware allo schema:
// - Quando un effetto LED è attivo, oppure un utente sta interagendo con la
//   pagina web, la scheda resta in modalità Active (WIFI_NONE_SLEEP, loop 1 ms)
//   per garantire animazioni fluide e risposte HTTP istantanee.
// - Quando gli effetti sono spenti (effect == 0) e non arrivano interazioni
//   esplicite per 5 minuti (Config::Power::kIdleToSleepMs), la scheda passa in
//   WIFI_LIGHT_SLEEP (DTIM listen interval 3) e porta la pausa del loop a 50 ms:
//   la CPU e la radio WiFi si spengono tra un beacon e l'altro del router.
// - Alla prima richiesta HTTP in ingresso, il router risveglia la scheda al
//   beacon successivo e WebController chiama notifyActivity(), riportando
//   immediatamente il dispositivo in modalità Active.
// ============================================================================
class PowerManager {
public:
  enum class Mode : uint8_t {
    Active = 0,
    LightSleep = 1
  };

  PowerManager()
      : mode_(Mode::Active),
        lastActivityMs_(0) {}

  // Inizializza il gestore in modalità attiva al boot
  void begin(uint32_t nowMs) {
    mode_ = Mode::Active;
    lastActivityMs_ = nowMs;
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
  }

  // Segnala un'attività esplicita (apertura pagina, comando, cambio orario,
  // accensione da scheduler): sveglia subito la scheda e azzera il timer sleep
  void notifyActivity(uint32_t nowMs) {
    lastActivityMs_ = nowMs;
    if (mode_ == Mode::LightSleep) {
      exitLightSleep();
    }
  }

  // Aggiorna la macchina a stati energetica in modo non bloccante
  void update(uint32_t nowMs, bool ledsActive) {
    if (ledsActive) {
      // Con i LED accesi la scheda deve restare attiva per pilotare i frame
      lastActivityMs_ = nowMs;
      if (mode_ == Mode::LightSleep) {
        exitLightSleep();
      }
      return;
    }

    // Con i LED spenti, dopo 5 minuti senza attività esplicite entra in Light Sleep
    if (mode_ == Mode::Active && (nowMs - lastActivityMs_) >= Config::Power::kIdleToSleepMs) {
      enterLightSleep();
    }
  }

  bool isSleeping() const {
    return mode_ == Mode::LightSleep;
  }

  // Restituisce lo stato leggibile per l'API JSON /status
  const char* stateName(bool ledsActive) const {
    if (ledsActive) {
      return "active";
    }
    return (mode_ == Mode::LightSleep) ? "sleep" : "idle_countdown";
  }

  // Secondi rimanenti prima dell'ingresso in Light Sleep (0 se attivo o già in sleep)
  uint32_t secondsUntilSleep(uint32_t nowMs, bool ledsActive) const {
    if (ledsActive || mode_ == Mode::LightSleep) {
      return 0;
    }
    const uint32_t elapsed = nowMs - lastActivityMs_;
    if (elapsed >= Config::Power::kIdleToSleepMs) {
      return 0;
    }
    return (Config::Power::kIdleToSleepMs - elapsed + 999UL) / 1000UL;
  }

  // Intervallo di pausa cooperativa nel loop() in base allo stato energetico
  uint32_t loopDelayMs() const {
    return (mode_ == Mode::LightSleep)
               ? Config::Power::kSleepLoopDelayMs
               : Config::Power::kActiveLoopDelayMs;
  }

private:
  void enterLightSleep() {
    mode_ = Mode::LightSleep;
    WiFi.setSleepMode(WIFI_LIGHT_SLEEP, Config::Power::kLightSleepDtim);
    LOG_PRINTLN(F("[Power] Ingresso in Light Sleep (risparmio energetico attivo)"));
  }

  void exitLightSleep() {
    mode_ = Mode::Active;
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    LOG_PRINTLN(F("[Power] Risveglio da Light Sleep -> modalita' attiva"));
  }

  Mode     mode_;
  uint32_t lastActivityMs_;
};
