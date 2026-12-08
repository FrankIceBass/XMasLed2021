#pragma once

#include <Arduino.h>

// ============================================================================
// Macro di logging su seriale
// Quando DEBUG_ENABLED == 0 tutte le chiamate vengono rimosse dal preprocessore
// a costo zero in termini di Flash, RAM e cicli CPU.
// ============================================================================
#ifndef DEBUG_ENABLED
#define DEBUG_ENABLED 1
#endif

#if DEBUG_ENABLED
  #define LOG_INIT(baud)      Serial.begin(baud)
  #define LOG_PRINT(msg)      Serial.print(msg)
  #define LOG_PRINTLN(msg)    Serial.println(msg)
  #define LOG_PRINTF(...)     Serial.printf(__VA_ARGS__)
#else
  #define LOG_INIT(baud)      ((void)0)
  #define LOG_PRINT(msg)      ((void)0)
  #define LOG_PRINTLN(msg)    ((void)0)
  #define LOG_PRINTF(...)     ((void)0)
#endif

// ============================================================================
// Configurazione centralizzata hardware e applicativa
// Scheda target: AZ-Delivery NodeMCU Lua V3 Lolin (ESP-12E / ESP8266)
// Tutte le costanti sono constexpr tipizzate per evitare macro non sicure.
// ============================================================================
namespace Config {

  // Parametri porta seriale per diagnostica e monitoraggio boot
  namespace SerialCfg {
    constexpr uint32_t kBaudRate = 115200;
  }

  // Mappatura GPIO verificata su NodeMCU Lua V3 Lolin (ESP-12E)
  namespace Pins {
    constexpr uint8_t kD0 = 16;  // GPIO16
    constexpr uint8_t kD1 = 5;   // GPIO5  (I2C SCL)
    constexpr uint8_t kD2 = 4;   // GPIO4  (I2C SDA)
    constexpr uint8_t kD3 = 0;   // GPIO0  (Pull-up 10k, boot strap)
    constexpr uint8_t kD4 = 2;   // GPIO2  (Pull-up 10k, LED integrato attivo BASSO)
    constexpr uint8_t kD5 = 14;  // GPIO14 (SPI SCK) -> Dati striscia NeoPixel
    constexpr uint8_t kD6 = 12;  // GPIO12 (SPI MISO)
    constexpr uint8_t kD7 = 13;  // GPIO13 (SPI MOSI)
    constexpr uint8_t kD8 = 15;  // GPIO15 (Pull-down 10k, SPI SS)

    constexpr uint8_t kOnboardLed = kD4;
    constexpr uint8_t kLedStrip   = kD5;
  }

  // Configurazione striscia LED indirizzabile NeoPixel (WS2812B / NEO_RGB)
  namespace Led {
    constexpr uint16_t kCount              = 50;  // Numero totale di LED sulla striscia
    constexpr uint8_t  kDefaultBrightness  = 255; // Luminosità 0..255 (ridurre se alimentatore al limite)
    constexpr uint8_t  kDefaultEffectId    = 2;   // Effetto predefinito all'avvio (2 = XMas 2021)
    constexpr uint32_t kMinFrameIntervalMs = 16;  // Limite minimo tra due show() (~60 Hz) per tutelare gli interrupt WiFi
  }

  // Configurazione rete WiFi, IP statico, mDNS e server HTTP
  namespace Network {
    constexpr const char* kSsid             = "YOUR_WIFI_SSID";
    constexpr const char* kPassword         = "YOUR_WIFI_PASSWORD";
    constexpr const char* kHostname         = "XMasLed2021";
    constexpr uint16_t    kHttpPort         = 80;
    constexpr uint32_t    kReconnectDelayMs = 10000; // Tentativo di riconnessione ogni 10 s se offline
    constexpr uint32_t    kStatusBlinkMs    = 500;   // Lampeggio LED integrato durante connessione

    // Configurazione IP statico sulla LAN domestica (con DNS primario + fallback per NTP)
    constexpr bool        kUseStaticIp      = true;
    constexpr uint8_t     kStaticIp[4]      = { 192, 168, 1, 51 };
    constexpr uint8_t     kGateway[4]       = { 192, 168, 1,  1 };
    constexpr uint8_t     kSubnet[4]        = { 255, 255, 255, 0 };
    constexpr uint8_t     kDnsPrimary[4]    = { 192, 168, 1,  1 };
    constexpr uint8_t     kDnsSecondary[4]  = {   8,   8, 8,  8 };
  }

  // Configurazione risparmio energetico (Automatic Light Sleep, zero modifiche hardware)
  namespace Power {
    constexpr uint32_t kIdleToSleepMs      = 300000UL; // 5 minuti (300.000 ms) di inattività a LED spenti prima dello sleep
    constexpr uint32_t kActiveLoopDelayMs  = 1;        // Yield cooperativo 1 ms in modalità attiva
    constexpr uint32_t kSleepLoopDelayMs   = 50;       // Pausa più lunga in Light Sleep per consentire alla CPU di dormire
    constexpr uint8_t  kLightSleepDtim     = 3;        // Intervallo DTIM listen in Light Sleep (bilancia consumo e reattività)
  }

  // Configurazione orologio NTP (SNTP nativo ESP8266, ora italiana con cambio ora legale automatico)
  namespace Time {
    constexpr const char* kTzEuropeRome = "CET-1CEST,M3.5.0,M10.5.0/3";
    constexpr const char* kNtpServer1   = "ntp1.inrim.it";   // Server NTP ufficiale italiano (INRIM)
    constexpr const char* kNtpServer2   = "pool.ntp.org";    // Fallback globale
    constexpr const char* kNtpServer3   = "time.nist.gov";   // Secondo fallback
    constexpr time_t      kMinValidEpoch = 1704067200;       // 2024-01-01 00:00:00 UTC (soglia validità sync NTP)
  }

  // Configurazione fascia oraria predefinita e salvataggio in EEPROM emulata
  namespace Schedule {
    constexpr bool    kDefaultEnabled     = false; // Disabilitata finché non viene attivata dalla pagina web
    constexpr uint8_t kDefaultStartHour   = 17;    // Accensione predefinita: 17:00
    constexpr uint8_t kDefaultStartMinute = 0;
    constexpr uint8_t kDefaultEndHour     = 23;    // Spegnimento predefinito: 23:30
    constexpr uint8_t kDefaultEndMinute   = 30;
    constexpr uint8_t kDefaultEffectId    = 2;     // Effetto da avviare nella fascia attiva (XMas 2021)
    constexpr size_t  kEepromSize         = 64;    // Dimensione area EEPROM emulata in Flash
  }

  // Parametri HTTP e serializzazione JSON a dimensione fissa (nessun VLA sullo stack)
  namespace Http {
    constexpr const char* kJsonContentType = "application/json";
    constexpr size_t      kResponseBufSize = 1024; // Capiente per lista 19 effetti + stato JSON
  }

} // namespace Config
