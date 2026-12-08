#pragma once

#include <ESP8266WebServer.h>
#include <ArduinoJson.h>
#include "Configuration.hpp"
#include "Effects.hpp"
#include "NetworkManager.hpp"
#include "PowerManager.hpp"
#include "TimeManager.hpp"
#include "ScheduleManager.hpp"
#include "SystemMonitor.hpp"
#include "WebPage.hpp"

// ============================================================================
// Controller HTTP & REST API per l'amministrazione della scheda
//
// Endpoint esposti:
// - GET  /         : Pagina di amministrazione responsive (servita da PROGMEM)
// - GET  /effects  : Elenco completo degli effetti disponibili (ID + nome)
// - GET  /status   : Stato live (effetto, NTP, Light Sleep, schedule, RAM/WiFi)
// - POST /command  : Selezione effetto {"effect": <id>} (0 = spegnimento)
// - GET  /schedule : Configurazione corrente della fascia oraria
// - POST /schedule : Aggiornamento e salvataggio EEPROM della fascia oraria
// - OPTIONS /*     : Gestione preflight CORS per client esterni
//
// Gestione risveglio (PowerManager):
// - Qualsiasi interazione esplicita (GET /, POST /command, POST /schedule,
//   oppure GET /status?wake=1) risveglia la scheda dal Light Sleep e azzera
//   il timer di inattività di 5 minuti.
// - Il polling automatico di GET /status NON azzera il timer di sleep, così
//   una scheda lasciata aperta sul browser con effetti spenti entra comunque
//   in Light Sleep dopo 5 minuti.
// ============================================================================
class WebController {
public:
  WebController(uint16_t port,
                EffectController& effects,
                const NetworkManager& network,
                PowerManager& power,
                const TimeManager& timeMgr,
                ScheduleManager& schedule,
                const SystemMonitor& sysMon)
      : server_(port),
        effects_(effects),
        network_(network),
        power_(power),
        timeMgr_(timeMgr),
        schedule_(schedule),
        sysMon_(sysMon) {}

  void begin() {
    server_.on("/", HTTP_GET, [this]() { handleRoot(); });
    server_.on("/effects", HTTP_GET, [this]() { handleEffects(); });
    server_.on("/status", HTTP_GET, [this]() { handleStatus(); });
    server_.on("/command", HTTP_POST, [this]() { handleCommand(); });
    server_.on("/schedule", HTTP_GET, [this]() { handleGetSchedule(); });
    server_.on("/schedule", HTTP_POST, [this]() { handlePostSchedule(); });

    // Preflight CORS per consentire chiamate AJAX anche da client esterni
    server_.on("/effects", HTTP_OPTIONS, [this]() { handleOptions(); });
    server_.on("/status", HTTP_OPTIONS, [this]() { handleOptions(); });
    server_.on("/command", HTTP_OPTIONS, [this]() { handleOptions(); });
    server_.on("/schedule", HTTP_OPTIONS, [this]() { handleOptions(); });

    server_.onNotFound([this]() { handleNotFound(); });
    server_.begin();
    LOG_PRINTF("[HTTP] Server avviato sulla porta %u\n", Config::Network::kHttpPort);
  }

  // Elabora eventuali richieste HTTP in ingresso senza bloccare il loop()
  void update() {
    server_.handleClient();
  }

private:
  void sendCorsHeaders() {
    server_.sendHeader(F("Access-Control-Allow-Origin"), F("*"));
    server_.sendHeader(F("Access-Control-Allow-Methods"), F("GET, POST, OPTIONS"));
    server_.sendHeader(F("Access-Control-Allow-Headers"), F("Content-Type"));
  }

  void handleOptions() {
    sendCorsHeaders();
    server_.send(204);
  }

  // Serve la pagina HTML direttamente dalla Flash (PROGMEM) e risveglia la scheda
  void handleRoot() {
    power_.notifyActivity(millis());
    sendCorsHeaders();
    server_.send_P(200, PSTR("text/html; charset=utf-8"), kAdminPageHtml);
  }

  // Restituisce l'elenco dinamico di tutti gli effetti registrati in EffectController
  void handleEffects() {
    JsonDocument doc;
    JsonArray arr = doc["effects"].to<JsonArray>();
    for (uint8_t i = 0; i < effects_.effectCount(); ++i) {
      JsonObject item = arr.add<JsonObject>();
      item["id"]   = i;
      item["name"] = effects_.effectName(i);
    }
    sendJson(200, doc);
  }

  // Restituisce lo stato completo del dispositivo (orario, sleep, schedule, diagnostica)
  void handleStatus() {
    const uint32_t now = millis();
    if (server_.hasArg(F("wake")) && server_.arg(F("wake")) == F("1")) {
      power_.notifyActivity(now);
    }

    const bool ledsActive = (effects_.currentEffectId() != 0);
    char timeBuf[16];
    char ipBuf[20];
    timeMgr_.formatTime(timeBuf, sizeof(timeBuf));
    network_.formatIp(ipBuf, sizeof(ipBuf));

    JsonDocument doc;
    doc["effect"]       = effects_.currentEffectId();
    doc["effectName"]   = effects_.currentEffectName();
    doc["effectCount"]  = effects_.effectCount();
    doc["time"]         = timeBuf;
    doc["timeSynced"]   = timeMgr_.isSynced();
    doc["powerState"]   = power_.stateName(ledsActive);
    doc["sleepInSec"]   = power_.secondsUntilSleep(now, ledsActive);
    doc["uptimeSec"]    = now / 1000UL;
    doc["cpuLoadPct"]   = sysMon_.cpuLoadPct();
    doc["cpuFreqMHz"]   = ESP.getCpuFreqMHz();
    doc["avgLoopUs"]    = sysMon_.avgLoopUs();
    doc["loopHz"]       = sysMon_.loopHz();
    doc["freeHeap"]     = ESP.getFreeHeap();
    doc["maxFreeBlock"] = ESP.getMaxFreeBlockSize();
    doc["heapFrag"]     = ESP.getHeapFragmentation();
    doc["ip"]           = ipBuf;
    doc["wifiRssi"]     = network_.rssi();
    doc["resetReason"]  = ESP.getResetReason();

    JsonObject sched = doc["schedule"].to<JsonObject>();
    appendScheduleFields(sched);

    sendJson(200, doc);
  }

  // Riceve un comando manuale di cambio effetto {"effect": <0..11>}
  void handleCommand() {
    const uint32_t now = millis();
    power_.notifyActivity(now);

    if (!server_.hasArg(F("plain"))) {
      sendResult(400, "Corpo richiesta mancante");
      return;
    }

    JsonDocument request;
    const DeserializationError err = deserializeJson(request, server_.arg(F("plain")));
    if (err) {
      LOG_PRINTF("[HTTP] Errore parsing JSON /command: %s\n", err.c_str());
      sendResult(422, err.c_str());
      return;
    }

    if (!request["effect"].is<int>()) {
      sendResult(400, "Campo 'effect' mancante o non valido");
      return;
    }

    const int requestedEffect = request["effect"].as<int>();
    if (requestedEffect < 0 || requestedEffect >= effects_.effectCount()) {
      sendResult(400, "ID effetto fuori intervallo");
      return;
    }

    // Il comando manuale sospende lo scheduler fino al successivo cambio fascia
    schedule_.notifyManualOverride();
    effects_.setEffect(static_cast<uint8_t>(requestedEffect), now);
    sendResult(200, "Comando eseguito correttamente");
  }

  // Restituisce la sola configurazione della fascia oraria
  void handleGetSchedule() {
    JsonDocument doc;
    appendScheduleFields(doc.to<JsonObject>());
    sendJson(200, doc);
  }

  // Aggiorna la fascia oraria di funzionamento e la salva in EEPROM
  void handlePostSchedule() {
    power_.notifyActivity(millis());

    if (!server_.hasArg(F("plain"))) {
      sendResult(400, "Corpo richiesta mancante");
      return;
    }

    JsonDocument request;
    const DeserializationError err = deserializeJson(request, server_.arg(F("plain")));
    if (err) {
      LOG_PRINTF("[HTTP] Errore parsing JSON /schedule: %s\n", err.c_str());
      sendResult(422, err.c_str());
      return;
    }

    if (!request["enabled"].is<bool>() ||
        !request["startHour"].is<int>() || !request["startMinute"].is<int>() ||
        !request["endHour"].is<int>()   || !request["endMinute"].is<int>() ||
        !request["effectId"].is<int>()) {
      sendResult(400, "Parametri programmazione incompleti o non validi");
      return;
    }

    const bool enabled = request["enabled"].as<bool>();
    const int sh  = request["startHour"].as<int>();
    const int sm  = request["startMinute"].as<int>();
    const int eh  = request["endHour"].as<int>();
    const int em  = request["endMinute"].as<int>();
    const int fx  = request["effectId"].as<int>();

    if (sh < 0 || sm < 0 || eh < 0 || em < 0 || fx <= 0 ||
        !schedule_.updateConfig(enabled,
                                static_cast<uint8_t>(sh), static_cast<uint8_t>(sm),
                                static_cast<uint8_t>(eh), static_cast<uint8_t>(em),
                                static_cast<uint8_t>(fx),
                                effects_.effectCount())) {
      sendResult(400, "Valori orario o effetto fuori intervallo");
      return;
    }

    sendResult(200, "Programmazione salvata");
  }

  void handleNotFound() {
    sendCorsHeaders();
    server_.send(404, F("text/plain"), F("Not Found"));
  }

  void appendScheduleFields(JsonObject sched) const {
    const ScheduleConfig& cfg = schedule_.config();
    sched["enabled"]        = (cfg.enabled != 0);
    sched["startHour"]      = cfg.startHour;
    sched["startMinute"]    = cfg.startMinute;
    sched["endHour"]        = cfg.endHour;
    sched["endMinute"]      = cfg.endMinute;
    sched["effectId"]       = cfg.effectId;
    sched["manualOverride"] = schedule_.isManualOverride();
  }

  void sendResult(int statusCode, const char* message) {
    JsonDocument doc;
    doc["message"] = message;
    doc["result"]  = (statusCode == 200) ? "OK" : "KO";
    sendJson(statusCode, doc);
  }

  // Serializza il JSON sul buffer membro della classe (0 byte sullo stack ESP8266)
  void sendJson(int statusCode, const JsonDocument& doc) {
    serializeJson(doc, responseBuf_, sizeof(responseBuf_));

    sendCorsHeaders();
    server_.send(statusCode, Config::Http::kJsonContentType, responseBuf_);
  }

  ESP8266WebServer      server_;
  EffectController&     effects_;
  const NetworkManager& network_;
  PowerManager&         power_;
  const TimeManager&    timeMgr_;
  ScheduleManager&      schedule_;
  const SystemMonitor&  sysMon_;
  char                  responseBuf_[Config::Http::kResponseBufSize];
};
