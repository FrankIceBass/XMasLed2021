#pragma once

#include <Arduino.h>
#include <time.h>
#include "Configuration.hpp"

// ============================================================================
// Gestore dell'orologio di sistema tramite NTP (SNTP nativo ESP8266)
//
// - Non richiede RTC esterno né librerie di terze parti.
// - Avvia configTime() con fuso orario POSIX italiano (TZ_Europe_Rome) non
//   appena il WiFi è connesso, gestendo automaticamente ora solare e legale.
// - Espone l'orario corrente senza allocazioni dinamiche (String) in heap.
// ============================================================================
class TimeManager {
public:
  TimeManager()
      : configured_(false),
        loggedFirstSync_(false) {}

  void begin() {
    configured_ = false;
    loggedFirstSync_ = false;
  }

  // Da chiamare periodicamente nel loop(): configura NTP al primo aggancio WiFi
  void update(bool wifiConnected) {
    if (wifiConnected && !configured_) {
      configTime(Config::Time::kTzEuropeRome,
                 Config::Time::kNtpServer1,
                 Config::Time::kNtpServer2,
                 Config::Time::kNtpServer3);
      configured_ = true;
      LOG_PRINTLN(F("[Time] Client NTP avviato (Europe/Rome)"));
    }

    if (configured_ && !loggedFirstSync_ && isSynced()) {
      loggedFirstSync_ = true;
      char buf[16];
      formatTime(buf, sizeof(buf));
      LOG_PRINTF("[Time] Orario NTP sincronizzato: %s\n", buf);
    }
  }

  // Verifica che l'orologio di sistema abbia ricevuto un epoch valido (>= 2024)
  bool isSynced() const {
    return time(nullptr) >= Config::Time::kMinValidEpoch;
  }

  // Restituisce i minuti trascorsi dalla mezzanotte (0..1439) se sincronizzato
  bool currentMinuteOfDay(uint16_t& outMinute) const {
    if (!isSynced()) {
      return false;
    }
    const time_t now = time(nullptr);
    struct tm localTm;
    localtime_r(&now, &localTm);
    outMinute = static_cast<uint16_t>(localTm.tm_hour * 60 + localTm.tm_min);
    return true;
  }

  // Formatta l'ora locale in "HH:MM:SS" dentro un buffer fornito dal chiamante
  void formatTime(char* buffer, size_t bufferSize) const {
    if (!isSynced()) {
      snprintf(buffer, bufferSize, "--:--:--");
      return;
    }
    const time_t now = time(nullptr);
    struct tm localTm;
    localtime_r(&now, &localTm);
    snprintf(buffer, bufferSize, "%02d:%02d:%02d",
             localTm.tm_hour, localTm.tm_min, localTm.tm_sec);
  }

private:
  bool configured_;
  bool loggedFirstSync_;
};
