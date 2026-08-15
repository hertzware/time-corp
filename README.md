# TIME CORP

Desk clock firmware for the [Waveshare ESP32-S3-Touch-LCD-1.83](https://www.waveshare.com/esp32-s3-touch-lcd-1.83.htm) — a small ESP32-S3 board with a 1.83" touch display, RTC, and IMU.

## What it does

The firmware turns the board into a retro-styled desk clock that also shows a live stock price.

- **Digital clock** — time, date, and a seconds progress bar
- **Stock ticker** — pulls the latest stock price via Yahoo Finance based on the current symbol
- **Voice Ticker Search** — Long-press anywhere on the touch screen to speak a company name (e.g. "Apple", "Google", "Netflix"). The clock transcribes it using Google Speech-to-Text, resolves it to the correct ticker symbol online via the Finnhub API, and updates the price instantly.
- **Finger-Release Recording** — Voice capture stops recording immediately as soon as you lift your finger (max limit 4 seconds).
- **Wi-Fi status** — shown in the header
- **Weather widget** — keyless auto-location resolution (via IP API) and current temperature + retro-arcade weather condition icons (Sunny, Cloudy, Rainy, Stormy, Snowy/Foggy)
- **4 color themes** — TRON Cyan, Cyberpunk, Matrix Green, Neon Magenta (tap to cycle)
- **Auto-rotation** — screen orientation follows device tilt via the IMU
- **Boot animation** — retro arcade-style "TIME CORP" splash on startup (backlight-delayed to prevent screen flicker)

Stock polling is market-aware: every 5 minutes while NASDAQ is open, every 2 hours when closed, with 30-second retries on failed fetches. Weather updates every 30 minutes with local IP-based location discovery.

## Hardware target

| Component | Chip / spec |
|-----------|-------------|
| MCU | ESP32-S3 (16MB flash, 8MB PSRAM) |
| Display | ST7789, 240×284 IPS LCD |
| Touch | CST816T capacitive |
| RTC | PCF85063 |
| IMU | QMI8658 (6-axis, used for auto-rotate) |
| Power | AXP2101 (PMIC, ALDO1 configured to 3.3V to power microphones) |
| Audio ADC | ES7210 (4-channel ADC for dual onboard analog mics) |
| Audio DAC | ES8311 (monaural output for speaker header) |

Built with PlatformIO, Arduino framework, target board `esp32-s3-devkitc-1`.

## Project layout

```
ESP/
├── include/
│   └── pin_config.h           ← Board pin mappings
├── lib/
│   ├── Arduino_DriveBus/      ← Vendored local driver bus library
│   └── esp_codec_dev/         ← Vendored audio codec abstraction library
├── src/
│   ├── main.cpp               ← Main controller loop and setup
│   ├── stock_service.h/.cpp   ← Stock fetching & market status module
│   ├── weather_service.h/.cpp ← Geolocation and weather fetch module
│   ├── voice_service.h/.cpp   ← Voice recording & transcription engine
│   ├── display_ui.h/.cpp      ← Digital clock drawing and weather icons
│   ├── boot_animations.h/.cpp ← Arcade loader & Outrun grid animations
│   ├── weather_sprites.h      ← Custom 16x16 pixel weather sprite maps
│   ├── config.h               ← Timezone, stock symbol, Wi-Fi include
│   ├── config.local.example.h ← Credentials template (safe to commit)
│   └── config.local.h         ← Your real Wi-Fi & API keys (gitignored)
├── platformio.ini             ← Build config and cloud library dependencies
├── partitions_16MB.csv        ← Flash partitions map (6.25MB app slots)
├── tools/
│   ├── monitor.py             ← Serial monitor + hardware reset utility
│   ├── capture_voice.py       ← Voice PCM capture and audio audition tool
│   └── capture_screenshot.py  ← Capture pixel-perfect screenshots over serial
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

| Library | Version / Source | Purpose |
|---------|------------------|---------|
| GFX Library for Arduino | `1.4.9` (PlatformIO Registry) | Display rendering |
| SensorLib | `0.1.6` (PlatformIO Registry) | RTC, IMU, touch drivers |
| ArduinoJson | `7.4.3` (PlatformIO Registry) | Parse JSON payloads |
| Arduino_DriveBus | Local `/lib` folder | SPI/I2C bus abstraction |
| esp_codec_dev | Local `/lib` folder | Audio codec abstraction layer |

*(Note: Library versions are pinned to ensure core compatibility and prevent compilation failures.)*

## Setup and Run

### 1. Configure Credentials

Credentials and API keys live in `src/config.local.h`, which is gitignored and never committed.

```bash
cp src/config.local.example.h src/config.local.h
```

Edit `src/config.local.h` to fill in your settings:

```cpp
#define WIFI_SSID "your_network"
#define WIFI_PASSWORD "your_password"

// Real keys needed for voice commands
#define GOOGLE_API_KEY "your_google_speech_to_text_key"
#define FINNHUB_API_KEY "your_finnhub_key_to_resolve_names_to_tickers"
```

Other settings (timezone, default stock symbol) are in `src/config.h`.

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

### 4. Capture & Audition Voice Recording

When `VOICE_CAPTURE_DUMP` is set to `1` in `src/config.h`, the device dumps raw base64-encoded PCM over the serial port. You can use the desktop Python helper to capture, decode, and play it back:

```bash
# Install dependencies
pip install pyserial

# Run the voice capture script (auto-resets the board, captures audio, writes WAV, and plays it)
./tools/capture_voice.py --play
```

### 5. Capture Live Screenshots

You can capture a pixel-perfect image of what is currently displayed on the clock screen over USB Serial without interrupting clock operation:

```bash
# Capture screenshot and save as PNG or BMP
./tools/capture_screenshot.py -o clock_screen.png --open
```
