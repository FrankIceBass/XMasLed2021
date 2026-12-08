# XMasLed2021

An older Christmas project originally built a few years ago to control a green pine garland fitted with addressable **NeoPixel (WS2812B)** LEDs, later refactored into a modular, non-blocking C++ firmware for **NodeMCU Lua V3 Lolin (ESP8266)**.

It provides a self-contained responsive web admin panel served directly from Flash (`PROGMEM`), **20 lighting modes** (off + 19 effects), automatic **NTP** clock synchronization, persistent daily scheduling in **EEPROM**, live system telemetry, and hardware-free **Automatic Light Sleep** power saving.

---

## Hardware & Components

* **Board**: **NodeMCU Lua V3 Lolin** (**ESP-12E / ESP8266**, 80 MHz CPU, 4 MB Flash, 3.3 V logic I/O, **CH340** USB-to-Serial bridge).
* **LED Strip**: 50 addressable **NeoPixel / WS2812B** LEDs (`NEO_RGB + NEO_KHZ800`), mounted on a green Christmas garland.
* **Pinout**:
  * **D5 (`GPIO14`)**: NeoPixel data line (`Config::Pins::kLedStrip`).
  * **D4 (`GPIO2`)**: Onboard LED (active LOW) used as WiFi connection status indicator.

---

## WiFi & IP Configuration

All network settings live in [Configuration.hpp](./Configuration.hpp) inside `namespace Config::Network`:

```cpp
namespace Network {
  constexpr const char* kSsid             = "YOUR_WIFI_SSID";
  constexpr const char* kPassword         = "YOUR_WIFI_PASSWORD";
  constexpr const char* kHostname         = "XMasLed2021";
  constexpr uint16_t    kHttpPort         = 80;
  constexpr uint32_t    kReconnectDelayMs = 10000;
  constexpr uint32_t    kStatusBlinkMs    = 500;

  // Static IP configuration (set kUseStaticIp = false to use DHCP)
  constexpr bool        kUseStaticIp      = true;
  constexpr uint8_t     kStaticIp[4]      = { 192, 168, 1, 51 };
  constexpr uint8_t     kGateway[4]       = { 192, 168, 1,  1 };
  constexpr uint8_t     kSubnet[4]        = { 255, 255, 255, 0 };
  constexpr uint8_t     kDnsPrimary[4]    = { 192, 168, 1,  1 };
  constexpr uint8_t     kDnsSecondary[4]  = {   8,   8, 8,  8 };
}
```

* **Change WiFi credentials**: update `kSsid` and `kPassword`.
* **Change the static IP address**: edit `kStaticIp` (and `kGateway` / `kSubnet` / `kDnsPrimary` if your router uses a different subnet). Keeping `kDnsSecondary = { 8, 8, 8, 8 }` ensures reliable NTP resolution.
* **Use a dynamic IP (DHCP)**: set `kUseStaticIp = false;`. The router will assign an IP automatically, and you can still reach the device via mDNS at `http://XMasLed2021.local` or check the assigned IP on the Serial Monitor (`115200` baud).

---

## Software Architecture

The firmware follows a modular, object-oriented C++ design with **100% static allocation** (no `new`/`delete`, no heap fragmentation, no stack VLAs):

* **Non-blocking cooperative loop**: no blocking `delay()` inside animations or networking. Every subsystem exposes an `update()` method driven by overflow-safe `millis()` timers.
* **ESP8266 (Xtensa LX106) CPU optimizations**:
  * Pure integer arithmetic—zero `float` operations and zero `/` or `%` divisions in per-pixel inner loops (using bit-shifts, `div255`, `wave8` curves, and 8.8 fixed-point accumulators).
  * `LedStrip` tracks a `dirty_` flag, skips redundant solid fills, and enforces a `>= 16 ms` minimum frame interval (~60 Hz cap) so bit-banged NeoPixel updates never starve WiFi interrupts.
  * Cooperative idle yield at the end of `loop()` (`1 ms` when active, `50 ms` in Light Sleep).
* **NTP Clock & Persistent Scheduling**:
  * Uses the native ESP8266 SNTP client (`ntp1.inrim.it`, `pool.ntp.org`, `time.nist.gov`) with POSIX timezone `Europe/Rome` (automatic DST handling).
  * Configurable on/off schedule from the web UI (default `17:00 – 23:30`, supports overnight ranges crossing midnight), stored in **EEPROM** with magic header + checksum, with manual override support until the next schedule boundary.
* **Power Saving (Automatic Light Sleep)**:
  * After **5 minutes** of inactivity with LEDs turned off (`effect == 0`), the board enters `WIFI_LIGHT_SLEEP` with no hardware modifications required. It wakes automatically when you open the web page, send a command, or when the schedule triggers.

---

## Code Structure

| File | Responsibility |
| :--- | :--- |
| [XMasLed2021.ino](./XMasLed2021.ino) | Composition root: statically instantiates all modules, initializes them in `setup()`, and orchestrates their `update()` calls in `loop()`. |
| [Configuration.hpp](./Configuration.hpp) | Centralized `constexpr` settings (`Config::Pins`, `Led`, `Network`, `Power`, `Time`, `Schedule`, `Http`) and compile-time serial logging macros. |
| [Color.hpp](./Color.hpp) | Lightweight `RgbColor` value type, curated color palettes (classic, icy blue, Christmas red/gold), and division-free math (`div255`, `wave8`, `scaled`, `lerp`, `addSaturated`, `fromWheel`). |
| [LedStrip.hpp](./LedStrip.hpp) | Hardware abstraction over `Adafruit_NeoPixel` with bounds checking, `dirty_` tracking, redundant solid-fill skipping, and frame-rate guarding. |
| [Effects.hpp](./Effects.hpp) | Polymorphic `IEffect` interface, declarative `SequenceEffect` engine, all **20 lighting modes** (`0..19`), and `EffectController` with static ownership. |
| [NetworkManager.hpp](./NetworkManager.hpp) | Non-blocking WiFi connection (`WIFI_STA`, static IP or DHCP, auto-reconnect), `MDNS.update()`, and onboard status LED on `D4`. |
| [PowerManager.hpp](./PowerManager.hpp) | Power state machine (`Active` ↔ `LightSleep`) with a 5-minute idle countdown when LEDs are off and instant wake on explicit activity. |
| [TimeManager.hpp](./TimeManager.hpp) | Native ESP8266 NTP synchronization and heap-free `HH:MM:SS` time formatting. |
| [ScheduleManager.hpp](./ScheduleManager.hpp) | Time-window evaluation, manual override handling, and checksum-protected EEPROM persistence. |
| [SystemMonitor.hpp](./SystemMonitor.hpp) | Lightweight telemetry measuring real active CPU load (%), average loop execution time (µs), and loop frequency (Hz) over 1-second windows. |
| [WebPage.hpp](./WebPage.hpp) | Self-contained responsive HTML/CSS/JS admin interface stored in Flash (`PROGMEM`, 0 bytes of RAM). |
| [WebController.hpp](./WebController.hpp) | HTTP server (`ESP8266WebServer`), JSON REST API (ArduinoJson 7) using a fixed-size class member buffer, and CORS headers. |
| [Web/main.html](./Web/main.html) | Standalone offline mockup of the web interface for local browser testing without a connected board. |

---

## HTTP REST API

* `GET /` — Serves the responsive web admin panel from `PROGMEM`.
* `GET /effects` — Returns the JSON list of all available effects (`id`, `name`).
* `GET /status` — Returns live device status (active effect, NTP clock, power/sleep state, schedule, CPU load, loop timing, IP, WiFi RSSI, free heap, fragmentation, uptime, reset reason).
* `POST /command` — Switches the active effect (`{"effect": <0..19>}`, where `0` turns LEDs off).
* `GET /schedule` / `POST /schedule` — Reads or saves the operating schedule (`enabled`, `startHour`, `startMinute`, `endHour`, `endMinute`, `effectId`) to EEPROM.

---

## Libraries & Dependencies

### Arduino Core
* **esp8266 by ESP8266 Community** (`v3.1.2`) — Target board: `NodeMCU 1.0 (ESP-12E Module)` (`esp8266:esp8266:nodemcuv2`).
  * Built-in libraries used: `ESP8266WiFi`, `ESP8266WebServer`, `ESP8266mDNS`, `EEPROM`, `time.h` (SNTP & POSIX TZ).

### External Libraries
* **Adafruit NeoPixel** (`v1.15.6`) — WS2812B LED strip driver.
* **ArduinoJson** (`v7.4.3`) — JSON serialization and deserialization for the REST API.

---

## Build & Upload

In **Arduino IDE**: select `NodeMCU 1.0 (ESP-12E Module)`, `CPU Frequency: 80 MHz`, `Upload Speed: 115200`, and upload `XMasLed2021.ino`.

Using `arduino-cli`:
```powershell
arduino-cli compile --fqbn esp8266:esp8266:nodemcuv2 --warnings all ".\src\XMasLed2021"
```
