# Chaster ESP32 Dashboard

[![Downloads](https://img.shields.io/github/downloads/jonny5509/chaster-ESP32/total?label=downloads)](https://github.com/jonny5509/chaster-ESP32/releases) [![Version](https://img.shields.io/github/v/release/jonny5509/chaster-ESP32?display_name=tag&sort=semver)](https://github.com/jonny5509/chaster-ESP32/releases/latest)

ESP32 dashboard for [Chaster](https://chaster.app) (`https://api.chaster.app`), rebuilt in the same architecture/style as the reference EmlaLock ESP32 dashboard flow (captive portal, Wi-Fi scan, local status/config/action APIs, embedded SPA) with a **matching handover flow**.

## Features

- Captive-portal setup AP with Wi-Fi scan: `lockdash` / `lockdash` (`http://192.168.4.1`)
- **Wearer / Key Holder** device roles with the same handover state machine as the reference: wearer setup → **Hand Over** → keyholder setup (AP) → locked Key Holder mode
- Configurable Wi-Fi, API base URL, wearer/keyholder **developer tokens (Bearer)**, dashboard view mode, and focused lock ID
- View modes: **My locks (wearer)** (`GET /locks?status=active`), **Keyholding locks** (`POST /keyholding/locks/search`), or **Focused lock** (`GET /locks/{lockId}`)
- Profile + lock list with quick “use for actions” selection
- Actions using the active token for the current device mode (scope/permission dependent): **freeze/unfreeze**, **time update** (`duration` seconds, +/-)

## Handover flow (same UX/flow)

1. **Wearer** configures Wi-Fi, wearer developer token, view mode, and optional lock ID.
2. Wearer selects **Hand Over**.
3. Firmware preserves previously stored wearer credentials privately in NVS, clears Wi-Fi, holder token, and view/lock selection, marks handover pending, and restarts the setup AP.
4. **Keyholder** connects to setup network and enters their Wi-Fi and **Key Holder developer token** (and desired view/lock). Wearer credentials are not shown/requested.
5. Dashboard runs in locked **Key Holder mode** (wearer credential controls hidden, handover/clear controls restricted per UI state).

> **API note:** Chaster authenticates requests with a bearer token for the acting user. In this dashboard the device uses the **configured token for the active device mode** (wearer token in wearer mode, keyholder token after handover). Preserved wearer credentials remain private on-device but are not used alongside the keyholder token in the same request.

## Setup

1. Open `chaster-esp32-dashboard/` in PlatformIO.
2. Build/upload, e.g. `pio run -e esp32dev -t upload -t monitor`.
3. Connect to AP `lockdash` / `lockdash` and open `http://192.168.4.1` if needed.
4. Configure as wearer or complete handover as keyholder. Use scopes appropriate to view/actions (e.g. `profile`, `locks*`, keyholding scopes as applicable).

## Security & notes

- Intended for trusted LAN/personal use; local web UI and config endpoints are unauthenticated. Do not expose to untrusted networks.
- Credentials stored in ESP32 NVS. Change default AP password for real deployments.
- Uses `WiFiClientSecure::setInsecure()` (no cert pinning) for simplicity.
- Migrates legacy single-token config (if present) to the new wearer/holder schema on load.
- API responses/permissions can evolve; dashboard is defensive and shows errors/raw details.

## Project layout

- `platformio.ini` - multi-board environments
- `partitions/esp32c3_ota.csv` - partition table for ESP32-C3 env
- `src/main.cpp` - firmware (WiFi/AP/captive portal, handover state, local API, Chaster proxy, embedded dashboard UI)
