#pragma once

#include <Arduino.h>

// ============================================================================
// Monitor leggero delle prestazioni CPU e del ciclo loop() su ESP8266
//
// Misura il tempo effettivo di lavoro attivo (micros()) prima del delay()
// cooperativo e calcola una volta al secondo:
// - Carico CPU stimato (%) = tempo_attivo / tempo_finestra
// - Tempo medio di esecuzione attiva di una iterazione del loop() (us)
// - Frequenza effettiva del loop (Hz)
//
// Le divisioni vengono eseguite UNA sola volta al secondo (impatto CPU nullo).
// ============================================================================
class SystemMonitor {
public:
  SystemMonitor()
      : windowStartUs_(0),
        accumBusyUs_(0),
        accumLoops_(0),
        cpuLoadPct_(0),
        avgLoopUs_(0),
        loopHz_(0) {}

  void begin() {
    windowStartUs_ = micros();
    accumBusyUs_ = 0;
    accumLoops_ = 0;
    cpuLoadPct_ = 0;
    avgLoopUs_ = 0;
    loopHz_ = 0;
  }

  // Registra la durata attiva (in microsecondi) dell'iterazione corrente del loop()
  void recordLoop(uint32_t busyUs, uint32_t nowUs) {
    accumBusyUs_ += busyUs;
    ++accumLoops_;

    const uint32_t elapsedUs = nowUs - windowStartUs_;
    if (elapsedUs >= kWindowUs) {
      // Calcola le metriche aggregate su una finestra di 1 secondo
      const uint32_t pct = (accumBusyUs_ * 100UL) / elapsedUs;
      cpuLoadPct_ = (pct > 100UL) ? 100U : static_cast<uint8_t>(pct);
      avgLoopUs_  = (accumLoops_ > 0) ? (accumBusyUs_ / accumLoops_) : 0;
      loopHz_     = accumLoops_;

      windowStartUs_ = nowUs;
      accumBusyUs_ = 0;
      accumLoops_ = 0;
    }
  }

  uint8_t  cpuLoadPct() const { return cpuLoadPct_; }
  uint32_t avgLoopUs()  const { return avgLoopUs_; }
  uint32_t loopHz()     const { return loopHz_; }

private:
  static constexpr uint32_t kWindowUs = 1000000UL; // Finestra di campionamento: 1 secondo

  uint32_t windowStartUs_;
  uint32_t accumBusyUs_;
  uint32_t accumLoops_;
  uint8_t  cpuLoadPct_;
  uint32_t avgLoopUs_;
  uint32_t loopHz_;
};
