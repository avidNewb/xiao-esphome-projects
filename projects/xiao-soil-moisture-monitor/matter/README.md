# XIAO Soil Moisture Sensor — Native Matter 1.5 over Thread (ESP32-C6)

Native **Matter 1.5 over Thread (Sleepy End Device / SED)** firmware for the **Seeed Studio XIAO Soil Moisture Sensor (SKU `114993632`)**, built on **ESP-IDF** + **`esp-matter` v1.6+**.

Exposes:
- **Soil Sensor** device type (`0x0045`) with **Soil Measurement** cluster (`0x0430`, integer `0–100%`)
- **Power Source** cluster (`0x002F`) for single-AA battery percentage & voltage (`mV`)
- **True Thread SED + Light Sleep** with **gated 200 kHz capacitive probe excitation** (probe PWM is only powered while sampling)

## Hardware Pinout (Seeed Studio XIAO ESP32-C6)

| Function | XIAO Pin | GPIO | Notes |
| :--- | :---: | :---: | :--- |
| Battery ADC | D0 | `GPIO0` | `ADC_ATTEN_DB_12`, `1200 mV` = 0%, `1500 mV` = 100% |
| Soil Sensor ADC | D1 | `GPIO1` | `ADC_ATTEN_DB_12`, higher voltage = drier |
| User Button | D2 | `GPIO2` | `INPUT_PULLUP`, active LOW |
| RF Switch Power | — | `GPIO3` | `LOW` = RF switch enabled |
| RF Antenna Select | — | `GPIO14` | `HIGH` = external/onboard antenna select |
| Yellow LED | D10 | `GPIO18` | Almost dry / status |
| Green LED | D8 | `GPIO19` | Normal moisture / calibration OK |
| Red LED | D9 | `GPIO20` | Dry / calibration error / reset |
| Probe Excitation | D3 | `GPIO21` | `200 kHz` LEDC PWM, `68%` duty cycle (gated) |

## Button Gestures (`GPIO2`)

| Gesture | Action |
| :--- | :--- |
| **1 short press** | Immediate moisture & battery read + Matter report + status LED flash (Red = Dry, Yellow = Almost Dry, Green = Normal) |
| **3 quick presses** | Dry/Wet calibration wizard (10s red blink → samples **Dry** in air; 3s pause; 10s green blink → samples **Wet** in water; saves to NVS) |
| **Hold 5 seconds** | Matter factory reset (red LED blink × 5, clears fabric credentials, re-enters BLE commissioning) |

## Build Requirements

Requires **`esp-matter` v1.6+** (which includes the Matter 1.5 **Soil Measurement `0x0430`** cluster and **Soil Sensor `0x0045`** device type) and the matching **ESP-IDF** version.

### Option A: Docker (`espressif/esp-matter`)

```powershell
# From PowerShell (with Docker Desktop running)
docker run --rm -it `
  -v "C:\git\avidMatter\xiao-esphome-projects\projects\xiao-soil-moisture-monitor\matter:/project" `
  -w /project `
  espressif/esp-matter:latest `
  bash -c "source \$IDF_PATH/export.sh && source \$ESP_MATTER_PATH/export.sh && idf.py set-target esp32c6 && idf.py build"
```

### Option B: WSL2 Ubuntu

```bash
export PATH="$HOME/.local/bin:$PATH"
export IDF_CCACHE_ENABLE=1
source ~/.espressif/v6.0.3/esp-idf/export.sh
source ~/.espressif/eim/esp-matter/export.sh
cd /mnt/c/git/avidMatter/xiao-esphome-projects/projects/xiao-soil-moisture-monitor/matter
idf.py set-target esp32c6
idf.py build
```

## Flashing (XIAO ESP32-C6 USB-C)

```powershell
esptool.py --chip esp32c6 -p COMx -b 460800 write_flash `
  0x0     build/bootloader/bootloader.bin `
  0x8000  build/partition_table/partition-table.bin `
  0x15000 build/ota_data_initial.bin `
  0x20000 build/xiao_soil_moisture_matter.bin
```

## Commissioning into Home Assistant (Thread)

1. Power on the sensor (with a **lithium AA** for outdoor temperature resilience).
2. In Home Assistant: **Settings → Devices & Services → Matter → Add Device**.
3. Use the Matter QR code / manual setup code printed on the USB serial log at boot (or default dev passcode `20202021`, discriminator `3840`).
4. Run the **3-press calibration wizard** in air (Dry) and a glass of water (Wet) — or adjust for your local soil once planted.
5. Plug the resulting `sensor.*_soil_moisture` entity into your **Irrigation Block Reason** template and **Irrigation** dashboard!
