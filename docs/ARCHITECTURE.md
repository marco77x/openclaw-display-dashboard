# 🏗️ OpenClaw Display Dashboard Architecture

## Overview

The project is a firmware dashboard for ESP32-S3 displays that polls OpenClaw endpoints and renders operational telemetry in real time.

## Data Flow

```txt
ESP32-S3 -> WiFi -> OpenClaw /health + /status (+ /agents fallback) -> JSON parse -> TFT render
```

## Runtime Loop

The loop has three periodic tasks:

- Data refresh (`DATA_REFRESH_MS`)
- Clock refresh (`CLOCK_REFRESH_MS`)
- Screen rotation (`SCREEN_SWITCH_MS`)

## Screens

1. Main Metrics
2. Agents Status
3. Cron Jobs Status

## Parsing Strategy

- `/health` is used as primary liveness and baseline metrics source
- `/status` is used for richer runtime/session/cron details
- `/agents` and bridge `/health` fallback are used when needed

## Robustness

- Safe converters (`toSafeInt`, `toSafeFloat`, `toSafeString`)
- Graceful fallback for missing JSON keys
- Non-blocking periodic polling model

## Versioning

Firmware version is declared in-code via:

```cpp
const char* DASHBOARD_VERSION = "1.0.0";
```
