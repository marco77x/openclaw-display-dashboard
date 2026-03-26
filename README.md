# 🦞 OpenClaw Display Dashboard

[![License: MIT](https://img.shields.io/badge/license-MIT-green.svg)](https://github.com/marco77x/openclaw-display-dashboard/blob/main/LICENSE)
[![GitHub Stars](https://img.shields.io/github/stars/marco77x/openclaw-display-dashboard?style=social)](https://github.com/marco77x/openclaw-display-dashboard/stargazers)
[![GitHub Release](https://img.shields.io/github/v/release/marco77x/openclaw-display-dashboard)](https://github.com/marco77x/openclaw-display-dashboard/releases)
[![ESP32-S3](https://img.shields.io/badge/board-ESP32--S3-blue.svg)](https://www.espressif.com/en/products/socs/esp32-s3)
[![Built with OpenClaw](https://img.shields.io/badge/built%20with-OpenClaw-purple.svg)](https://github.com/openclaw/openclaw)

A real-time OpenClaw monitoring dashboard for ESP32-S3 displays.

Current firmware version: **1.0.0**

## Features

- WiFi + NTP clock integration
- OpenClaw health/status polling
- 3 rotating screens:
  - Main Metrics
  - Agents Status
  - Cron Jobs Status
- OpenClaw logo in header
- LAN-friendly and lightweight rendering

## Screens

1. **Main Metrics**
   - Gateway status
   - HTTP code
   - OpenClaw runtime version
   - Node label
   - Running/pending jobs
   - Online agents
   - CPU/RAM usage

2. **Agents Status**
   - Agent list
   - Per-agent status color indicator

3. **Cron Jobs Status**
   - Recent cron runs
   - Unique cron jobs
   - Last cron job ID
   - Last run timestamp
   - Last result status
   - Pending queue size

## Requirements

- ESP32-S3 with display (TFT_eSPI supported)
- Arduino IDE / PlatformIO
- Libraries:
  - `TFT_eSPI`
  - `ArduinoJson` (v6)

## Configuration

Edit these values in `openclaw_s3_monitor.ino`:

- `WIFI_SSID`
- `WIFI_PASSWORD`
- `OPENCLAW_BASE_URL`
- `OPENCLAW_BRIDGE_FALLBACK_URL`

Example OpenClaw URL:

```txt
http://192.168.1.100:8790
```

## Build & Flash

### Arduino IDE

1. Install required libraries
2. Open `openclaw_s3_monitor.ino`
3. Select your ESP32-S3 board and port
4. Upload

### PlatformIO

Use the same sketch logic in your project and ensure dependencies are installed.

## Project Structure

```txt
openclaw-display-dashboard/
├── openclaw_s3_monitor.ino
├── README.md
├── CHANGELOG.md
├── LICENSE
└── docs/
    └── ARCHITECTURE.md
```

## Security Notes

- Do not commit real WiFi credentials
- Do not commit private LAN/internal endpoint details if sensitive
- Keep tokens/secrets outside source files

## License

MIT — use it, modify it, share it.
