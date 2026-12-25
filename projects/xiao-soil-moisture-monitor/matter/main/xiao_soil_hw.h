#pragma once

#include <cstdint>
#include <functional>

#include "esp_err.h"

namespace xiao_soil {

// Exact pin mapping from Seeed Studio XIAO Soil Moisture Monitor factory YAML
constexpr int PIN_BATTERY_ADC = 0;      // D0 / GPIO0 (ADC1_CH0)
constexpr int PIN_SOIL_ADC = 1;         // D1 / GPIO1 (ADC1_CH1)
constexpr int PIN_BUTTON = 2;           // D2 / GPIO2 (INPUT_PULLUP, active LOW)
constexpr int PIN_RF_SWITCH_PWR = 3;    // LOW = RF switch powered ON
constexpr int PIN_RF_ANT_SELECT = 14;   // HIGH = onboard/external antenna select
constexpr int PIN_LED_YELLOW = 18;      // D10 / GPIO18
constexpr int PIN_LED_GREEN = 19;       // D8  / GPIO19
constexpr int PIN_LED_RED = 20;         // D9  / GPIO20
constexpr int PIN_PROBE_PWM = 21;       // D3  / GPIO21 (200 kHz LEDC, 68% duty)

// Default calibration bounds (mV) until user runs 3-press calibration wizard
// Note: capacitive probe reads HIGHER voltage when DRY, LOWER voltage when WET.
constexpr int DEFAULT_DRY_MV = 2400;
constexpr int DEFAULT_WET_MV = 1100;

// AA battery voltage mapping (mV) matching factory YAML
constexpr int BAT_EMPTY_MV = 1200;
constexpr int BAT_FULL_MV = 1500;

// Thresholds matching factory YAML (ref_dry = 0.23, ref_wet = 0.58)
enum class MoistureStatus : uint8_t {
    Dry = 0,
    AlmostDry = 1,
    Normal = 2,
};

struct Measurement {
    int soil_mv;
    uint8_t moisture_pct;       // 0..100 whole percent (Matter 0x0430)
    MoistureStatus status;
    int battery_mv;
    uint8_t battery_pct;        // 0..100 whole percent
};

struct Calibration {
    int dry_mv;
    int wet_mv;
};

using ButtonCallback = std::function<void()>;

class Hardware {
public:
    esp_err_t init();

    // Reads soil moisture (enabling 200 kHz probe PWM only during measurement)
    // and AA battery voltage, then powers the probe PWM back off.
    Measurement sample();

    // Blinks status LED once to reflect moisture level
    void flash_status(MoistureStatus status);

    // Runs blocking dry (10s red blink) -> wet (10s green blink) calibration
    // wizard and persists valid bounds to NVS. Returns true if saved.
    bool run_calibration_wizard();

    // LED helpers
    void set_leds(bool red, bool yellow, bool green);
    void blink_led(int gpio, int count, int on_ms, int off_ms);

    // Calibration accessors
    Calibration calibration() const { return cal_; }
    esp_err_t save_calibration(int dry_mv, int wet_mv);

    // Button gesture callbacks (dispatched from a dedicated FreeRTOS task)
    void set_callbacks(ButtonCallback on_single_press,
                       ButtonCallback on_triple_press,
                       ButtonCallback on_factory_reset);

private:
    esp_err_t init_rf_switch_();
    esp_err_t init_leds_();
    esp_err_t init_pwm_();
    esp_err_t init_adc_();
    esp_err_t init_button_();
    void load_calibration_();

    void set_probe_pwm_(bool enable);
    int read_adc_mv_avg_(int channel, int samples, int delay_ms);
    uint8_t mv_to_moisture_pct_(int mv) const;
    MoistureStatus pct_to_status_(uint8_t pct) const;
    static uint8_t mv_to_battery_pct_(int mv);

    static void button_task_trampoline_(void *arg);
    void button_task_();

    Calibration cal_{DEFAULT_DRY_MV, DEFAULT_WET_MV};
    void *adc_handle_{nullptr};
    void *adc_cali_soil_{nullptr};
    void *adc_cali_bat_{nullptr};
    bool has_cali_soil_{false};
    bool has_cali_bat_{false};

    ButtonCallback on_single_press_;
    ButtonCallback on_triple_press_;
    ButtonCallback on_factory_reset_;
};

}  // namespace xiao_soil
