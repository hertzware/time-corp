# TIME CORP

Desk clock firmware for the [Waveshare ESP32-S3-Touch-LCD-1.83](https://www.waveshare.com/esp32-s3-touch-lcd-1.83.htm) — a small ESP32-S3 board with a 1.83" touch display, RTC, and IMU.

## What it does

The firmware turns the board into a retro-styled desk clock that also shows a live stock price.

- **Digital clock** — time, date, and a seconds progress bar
- **Stock ticker** — configurable symbol (default `GOOG`) via Yahoo Finance
- **Wi-Fi status** — shown in the header
- **Weather widget** — keyless auto-location resolution (via IP API) and current temperature + retro-arcade weather condition icons (Sunny, Cloudy, Rainy, Stormy, Snowy/Foggy)
- **4 color themes** — TRON Cyan, Cyberpunk, Matrix Green, Neon Magenta (tap to cycle)
- **Auto-rotation** — screen orientation follows device tilt via the IMU
- **Boot animation** — retro arcade-style "TIME CORP" splash on startup (backlight-delayed to prevent screen flicker)

Stock polling is market-aware: every 5 minutes while NASDAQ is open, every 2 hours when closed, with 30-second retries on failed fetches. Weather updates every 30 minutes with local IP-based location discovery.

## Hardware target

| Component | Chip / spec |
|-----------|-------------|
| MCU | ESP32-S3 (16MB flash, PSRAM) |
| Display | ST7789, 240×284 IPS LCD |
| Touch | CST816T capacitive |
| RTC | PCF85063 |
| IMU | QMI8658 (6-axis, used for auto-rotate) |
| Power | AXP2101 (defined in pin config, not used in app code yet) |

Built with PlatformIO, Arduino framework, target board `esp32-s3-devkitc-1`.

## Project layout

```
ESP/
├── include/
│   └── pin_config.h           ← Board pin mappings
├── lib/
│   └── Arduino_DriveBus/      ← Vendored local driver bus library
├── src/
│   ├── main.cpp               ← Main controller loop and setup
│   ├── stock_service.h/.cpp   ← Stock fetching & market status module
│   ├── weather_service.h/.cpp ← Geolocation and weather fetch module
│   ├── display_ui.h/.cpp      ← Digital clock drawing and weather icons
│   ├── boot_animations.h/.cpp ← Arcade loader & Outrun grid animations
│   ├── weather_sprites.h      ← Custom 16x16 pixel weather sprite maps
│   ├── config.h               ← Timezone, stock symbol, Wi-Fi include
│   ├── config.local.example.h ← Credentials template (safe to commit)
│   └── config.local.h         ← Your real Wi-Fi (gitignored)
├── platformio.ini             ← Build config and cloud library dependencies
├── tools/
│   └── monitor.py             ← Serial monitor + hardware reset utility
└── waveshare_repo/            ← Vendor reference repo (gitignored)
```

The repository is fully standalone and ready for git. The large vendor repository `waveshare_repo/` is ignored by `.gitignore` to prevent bloat.

## Architecture

```
Boot → Init peripherals → Arcade boot animation → Main loop
                                                      │
          ┌──────────────────┬────────────────────────┴────────────────────────┬──────────────────┐
          ▼                  ▼                                                 ▼                  ▼
     Touch events         IMU read                                     WiFi/NTP/Stock Fetch  Draw clock UI
    (cycle theme)      (auto-rotate)                                       (as needed)         (@ 1 Hz)
```

### Main loop

1. **Touch** — single tap cycles color themes (400ms debounce)
2. **IMU** — reads accelerometer to auto-rotate display (250ms debounce)
3. **Wi-Fi** — reconnects every 15s if dropped; on connect, syncs NTP and fetches stock
4. **Display** — redraws clock once per second (or on forced refresh)

### Dependencies

All dependencies are declared in `platformio.ini` and resolve automatically during build:

| Library | Version / Source | Purpose |
|---------|------------------|---------|
| GFX Library for Arduino | `1.4.9` (PlatformIO Registry) | Display rendering |
| SensorLib | `0.1.6` (PlatformIO Registry) | RTC, IMU, touch drivers |
| ArduinoJson | `7.4.3` (PlatformIO Registry) | Parse Yahoo Finance JSON |
| Arduino_DriveBus | Local `/lib` folder | SPI/I2C bus abstraction |

*(Note: Library versions are pinned to ensure core compatibility and prevent compilation failures.)*

## Setup and Run

### 1. Configure Wi-Fi
Wi-Fi credentials live in `src/config.local.h`, which is gitignored and never committed.

```bash
cp src/config.local.example.h src/config.local.h
```

Edit `src/config.local.h` with your SSID and password:

```cpp
#define WIFI_SSID "your_network"
#define WIFI_PASSWORD "your_password"
```

Other settings (timezone, stock symbol) are in `src/config.h`.

### 2. Build & Flash
PlatformIO will automatically download the required libraries and build the binary:

```bash
# Build and upload to the board
pio run -t upload
```

### 3. Monitor Serial Output
Run the custom Python script to trigger a hardware reset and monitor boot logs:

```bash
./tools/monitor.py
```

Use `Ctrl+C` to close the serial monitor connection.
