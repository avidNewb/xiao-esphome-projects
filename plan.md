# xiao-esphome-projects — Project Plan & Status

## Goal
Complete, test, and publish (or PR upstream) the native Matter 1.5 over Thread Sleepy End Device (SED) firmware for the Seeed Studio XIAO Soil Moisture Sensor (`matter-soil-sensor` branch).

## Current State (as of 2026-12-26)
- Active on branch `matter-soil-sensor` (latest commit `875d3cb`, 2026-12-24: `Add XIAO soil moisture monitor Matter firmware`, 11 files / 919 insertions under `projects/xiao-soil-moisture-monitor/matter/`).
- Upstream `xiao-esphome-projects` projects, web installer (`gadgets.seeed.cc`), and GitHub Actions workflows are intact.

## Next Steps
- [ ] Build `projects/xiao-soil-moisture-monitor/matter` with `espressif/esp-matter:latest` (v1.6+) and flash to a physical XIAO ESP32-C6 Soil Moisture Sensor (`SKU 114993632`).
- [ ] Commission to Home Assistant Thread network and verify `Soil Measurement (0x0430)` + `Power Source (0x002F)` reporting, 3-press dry/wet NVS calibration, and light-sleep battery draw.
- [ ] Decide whether to merge `matter-soil-sensor` into `avidMatter` (`xiao_soil`), keep both synced, or open a PR against upstream Seeed-Studio `xiao-esphome-projects` (and update `projects/xiao-soil-moisture-monitor/README.md` / CI if appropriate).

## Completed Milestones
- [x] Implemented `projects/xiao-soil-moisture-monitor/matter/` (`app_main.cpp`, `xiao_soil_hw.cpp/.h`, `CHIPProjectConfig.h`, `partitions.csv`, `sdkconfig.defaults.esp32c6`, `README.md`).

## Known Issues / Blockers / Open Questions
- Requires `esp-matter` v1.6+ for Matter 1.5 `0x0045` / `0x0430` support; older SDKs will fail to compile.

## Session Handoff Note
Update `Current State` and checkboxes in this file before ending a session.
