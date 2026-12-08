#pragma once

#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include "Configuration.hpp"

// ============================================================================
// Non-Blocking WiFi & mDNS Manager for ESP8266 (NodeMCU Lolin V3)
// - Rate-limits WiFi.status() polling to avoid unnecessary SDK overhead
// - Configures WIFI_STA, persistent(false), autoReconnect(true), WIFI_NONE_SLEEP
// - Drives onboard LED (GPIO2 / D4, active LOW) to reflect connection state
// ============================================================================
class NetworkManager {
public:
  NetworkManager(const char* ssid, const char* password, const char* hostname)
      : ssid_(ssid),
        password_(password),
        hostname_(hostname),
        connected_(false),
        mdnsStarted_(false),
        lastStatusCheckMs_(0),
        lastReconnectAttemptMs_(0),
        lastBlinkMs_(0),
        ledOn_(false) {}

  void begin(uint32_t nowMs) {
    pinMode(Config::Pins::kOnboardLed, OUTPUT);
    setStatusLed(true); // ON while connecting

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    WiFi.hostname(hostname_);

    // Applica l'indirizzo IP statico configurato (con DNS per sincronizzazione NTP)
    if (Config::Network::kUseStaticIp) {
      const IPAddress localIp(Config::Network::kStaticIp[0], Config::Network::kStaticIp[1],
                              Config::Network::kStaticIp[2], Config::Network::kStaticIp[3]);
      const IPAddress gateway(Config::Network::kGateway[0], Config::Network::kGateway[1],
                              Config::Network::kGateway[2], Config::Network::kGateway[3]);
      const IPAddress subnet(Config::Network::kSubnet[0], Config::Network::kSubnet[1],
                             Config::Network::kSubnet[2], Config::Network::kSubnet[3]);
      const IPAddress dns1(Config::Network::kDnsPrimary[0], Config::Network::kDnsPrimary[1],
                           Config::Network::kDnsPrimary[2], Config::Network::kDnsPrimary[3]);
      const IPAddress dns2(Config::Network::kDnsSecondary[0], Config::Network::kDnsSecondary[1],
                           Config::Network::kDnsSecondary[2], Config::Network::kDnsSecondary[3]);
      if (!WiFi.config(localIp, gateway, subnet, dns1, dns2)) {
        LOG_PRINTLN(F("[WiFi] Attenzione: configurazione IP statico fallita"));
      } else {
        LOG_PRINTF("[WiFi] IP statico configurato: %s\n", localIp.toString().c_str());
      }
    }

    LOG_PRINTF("[WiFi] Connecting to '%s'...\n", ssid_);
    WiFi.begin(ssid_, password_);
    lastStatusCheckMs_ = nowMs;
    lastReconnectAttemptMs_ = nowMs;
  }

  void update(uint32_t nowMs) {
    if (mdnsStarted_) {
      MDNS.update();
    }

    // Rate-limit WiFi status checks to 10 Hz (every 100 ms)
    if ((nowMs - lastStatusCheckMs_) < kStatusCheckIntervalMs) {
      return;
    }
    lastStatusCheckMs_ = nowMs;

    const bool isUp = (WiFi.status() == WL_CONNECTED);

    if (isUp) {
      if (!connected_) {
        connected_ = true;
        setStatusLed(false); // OFF when connected
        LOG_PRINTF("[WiFi] Connected! IP: %s, RSSI: %d dBm\n",
                   WiFi.localIP().toString().c_str(), WiFi.RSSI());
        startMdns();
      }
      return;
    }

    // Disconnected path
    if (connected_) {
      connected_ = false;
      mdnsStarted_ = false;
      LOG_PRINTLN(F("[WiFi] Connection lost, waiting for reconnect..."));
    }

    // Blink onboard LED while connecting/reconnecting
    if ((nowMs - lastBlinkMs_) >= Config::Network::kStatusBlinkMs) {
      lastBlinkMs_ = nowMs;
      setStatusLed(!ledOn_);
    }

    // Periodic reconnect kick if still offline
    if ((nowMs - lastReconnectAttemptMs_) >= Config::Network::kReconnectDelayMs) {
      lastReconnectAttemptMs_ = nowMs;
      LOG_PRINTLN(F("[WiFi] Retrying WiFi.reconnect()..."));
      WiFi.reconnect();
    }
  }

  bool isConnected() const {
    return connected_;
  }

  int32_t rssi() const {
    return connected_ ? WiFi.RSSI() : 0;
  }

  // Formatta l'indirizzo IP corrente in un buffer senza allocare String sull'heap
  void formatIp(char* buffer, size_t bufferSize) const {
    if (!connected_) {
      snprintf(buffer, bufferSize, "0.0.0.0");
      return;
    }
    const IPAddress ip = WiFi.localIP();
    snprintf(buffer, bufferSize, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  }

private:
  static constexpr uint32_t kStatusCheckIntervalMs = 100;

  void startMdns() {
    if (MDNS.begin(hostname_)) {
      mdnsStarted_ = true;
      MDNS.addService("http", "tcp", Config::Network::kHttpPort);
      LOG_PRINTF("[mDNS] Responder started: http://%s.local\n", hostname_);
    } else {
      mdnsStarted_ = false;
      LOG_PRINTLN(F("[mDNS] Failed to start responder"));
    }
  }

  // NodeMCU Lolin V3 onboard LED on D4 (GPIO2) is active LOW
  void setStatusLed(bool on) {
    ledOn_ = on;
    digitalWrite(Config::Pins::kOnboardLed, on ? LOW : HIGH);
  }

  const char* ssid_;
  const char* password_;
  const char* hostname_;
  bool        connected_;
  bool        mdnsStarted_;
  uint32_t    lastStatusCheckMs_;
  uint32_t    lastReconnectAttemptMs_;
  uint32_t    lastBlinkMs_;
  bool        ledOn_;
};
