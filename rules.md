# xiao-esphome-projects — Project Rules & Context

> Keep [plan.md](plan.md) updated at the end of each work session.

## Project Overview & Branch Context
- **Fork**: Fork of Seeed Studio's `xiao-esphome-projects` (`ESPHome` YAML projects + `ESP-IDF` C5 Zigbee Router / OpenThread RCP + web installer).
- **Active Branch**: `matter-soil-sensor` (custom branch adding native **Matter 1.5 over Thread SED** firmware for the Seeed Studio XIAO Soil Moisture Sensor `SKU 114993632`).
- **Matter Soil Sensor Stack**: ESP-IDF + `esp-matter` v1.6+ (required for Matter 1.5 `Soil Sensor 0x0045` and `Soil Measurement 0x0430` cluster + `Power Source 0x002F`).

## Repository Map
- `projects/xiao-soil-moisture-monitor/matter/` — Custom Matter 1.5 over Thread SED firmware (`app_main.cpp`, `xiao_soil_hw.cpp/.h`, `CHIPProjectConfig.h`, `partitions.csv`, `sdkconfig.defaults.esp32c6`, `README.md`)
- `projects/xiao-soil-moisture-monitor/` — Upstream ESPHome Wi-Fi and `zigbee/` (ESPHome 2026.12.0+) configs
- `projects/xiao-esp32-c5-openthread-rcp/` — Standalone ESP-IDF USB OpenThread RCP for XIAO ESP32-C5
- `projects/xiao-esp32-c5-zigbee-router/` — Standalone ESP-IDF Zigbee router for XIAO ESP32-C5
- `projects/` — 10+ other Seeed XIAO ESPHome projects (energy meter, IoT button, IR mate, mmWave, W5500, relays)
- `.github/workflows/` — CI (`ci.yml`, `ci-openthread-rcp.yml`), `publish-firmware.yml`, `publish-pages.yml`

## Build & Verification Commands (`matter-soil-sensor`)
```powershell
# Build Matter Soil Moisture Sensor via official espressif/esp-matter Docker image:
docker run --rm -it `
  -v "C:\git\avidMatter\xiao-esphome-projects\projects\xiao-soil-moisture-monitor\matter:/project" `
  -w /project `
  espressif/esp-matter:latest `
  bash -c "source `$IDF_PATH/export.sh && source `$ESP_MATTER_PATH/export.sh && idf.py set-target esp32c6 && idf.py build"
```

## Hardware Pinout (`XIAO ESP32-C6` Soil Moisture Sensor)
- `GPIO0` (`D0`): Battery ADC (`1200 mV` = 0%, `1500 mV` = 100%)
- `GPIO1` (`D1`): Soil Sensor ADC (higher voltage = drier)
- `GPIO2` (`D2`): User Button (`INPUT_PULLUP`, active-low): 1 press = read/report, 3 presses = dry/wet NVS calibration, 5 s hold = Matter factory reset
- `GPIO3` (`LOW` = RF switch enabled), `GPIO14` (`HIGH` = antenna select)
- `GPIO18` (`D10` Yellow LED), `GPIO19` (`D8` Green LED), `GPIO20` (`D9` Red LED)
- `GPIO21` (`D3`): Gated 200 kHz LEDC PWM (68% duty, powered only while sampling)

## Hard Guardrails & Handoff Protocol
- Keep `matter/` self-contained under `projects/xiao-soil-moisture-monitor/matter/` so upstream ESPHome/Zigbee configs and CI workflows stay intact.
- Do not change `GPIO3` / `GPIO14` RF switch/antenna settings on XIAO ESP32-C6 without RF range testing.
- **Handoff**: Update [plan.md](plan.md) with build results, commissioning/HA test outcomes, or upstream PR status.
