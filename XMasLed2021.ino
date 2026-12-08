#include "Configuration.hpp"
#include "LedStrip.hpp"
#include "Effects.hpp"
#include "NetworkManager.hpp"
#include "PowerManager.hpp"
#include "TimeManager.hpp"
#include "ScheduleManager.hpp"
#include "SystemMonitor.hpp"
#include "WebController.hpp"

// ============================================================================
// Composition Root dell'applicazione XMasLed2021 (NodeMCU Lua V3 Lolin)
//
// Tutti i componenti sono allocati staticamente (zero new/delete, zero
// frammentazione heap) e operano in modo cooperativo non bloccante tramite
// millis(), gestendo:
// - Animazioni NeoPixel ad alta efficienza CPU (Effects + LedStrip)
// - Connettività WiFi con IP statico 192.168.1.51 e mDNS (NetworkManager)
// - Sincronizzazione oraria NTP per l'Italia (TimeManager)
// - Fascia oraria persistente in EEPROM (ScheduleManager)
// - Risparmio energetico Automatic Light Sleep dopo 5 min a LED spenti (PowerManager)
// - Telemetria live del carico CPU e durata loop() (SystemMonitor)
// - Interfaccia Web di amministrazione servita da PROGMEM + API REST (WebController)
// ============================================================================
static LedStrip         gStrip(Config::Led::kCount, Config::Pins::kLedStrip);
static EffectController gEffects(gStrip);
static NetworkManager   gNetwork(Config::Network::kSsid,
                                 Config::Network::kPassword,
                                 Config::Network::kHostname);
static PowerManager     gPower;
static TimeManager      gTime;
static ScheduleManager  gSchedule;
static SystemMonitor    gSysMon;
static WebController    gWeb(Config::Network::kHttpPort,
                             gEffects,
                             gNetwork,
                             gPower,
                             gTime,
                             gSchedule,
                             gSysMon);

void setup() {
  LOG_INIT(Config::SerialCfg::kBaudRate);
  LOG_PRINTLN(F("\n=== Avvio XMasLed2021 ==="));
  LOG_PRINTF("[Boot] Motivo reset: %s | RAM libera: %u B | CPU: %u MHz\n",
             ESP.getResetReason().c_str(), ESP.getFreeHeap(), ESP.getCpuFreqMHz());

  // Seme casuale ricavato dal contatore cicli CPU per effetti random
  randomSeed(ESP.getCycleCount());

  const uint32_t now = millis();
  gStrip.begin(Config::Led::kDefaultBrightness);
  gEffects.begin(now);
  gSchedule.begin(gEffects.effectCount());
  gNetwork.begin(now);
  gPower.begin(now);
  gTime.begin();
  gSysMon.begin();
  gWeb.begin();
}

void loop() {
  const uint32_t loopStartUs = micros();
  const uint32_t now = millis();

  // 1. Gestione rete WiFi (IP statico) + mDNS (polling rate-limited)
  gNetwork.update(now);

  // 2. Sincronizzazione orologio di sistema via NTP appena il WiFi è pronto
  gTime.update(gNetwork.isConnected());

  // 3. Elaborazione richieste pagina web e API REST
  gWeb.update();

  // 4. Valutazione fascia oraria accensione/spegnimento (1 volta al secondo)
  gSchedule.update(now, gTime, gEffects, gPower);

  // 5. Avanzamento animazione LED corrente (non bloccante, con frame guard)
  gEffects.update(now);

  // 6. Gestione transizione Active <-> Light Sleep dopo 5 min a LED spenti
  gPower.update(now, gEffects.currentEffectId() != 0);

  // 7. Registra il tempo di lavoro attivo CPU prima della pausa cooperativa
  const uint32_t workEndUs = micros();
  gSysMon.recordLoop(workEndUs - loopStartUs, workEndUs);

  // 8. Cede la CPU allo scheduler idle dell'SDK (1 ms attivo, 50 ms in Light Sleep)
  delay(gPower.loopDelayMs());
}
