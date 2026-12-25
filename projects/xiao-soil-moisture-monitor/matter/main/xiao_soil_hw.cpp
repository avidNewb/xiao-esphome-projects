#include "xiao_soil_hw.h"

#include <algorithm>
#include <cmath>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace xiao_soil {

static const char *TAG = "xiao_soil_hw";
static const char *NVS_NS = "xiao_soil";
static const char *NVS_KEY_DRY = "dry_mv";
static const char *NVS_KEY_WET = "wet_mv";

static constexpr ledc_mode_t PWM_MODE = LEDC_LOW_SPEED_MODE;
static constexpr ledc_timer_t PWM_TIMER = LEDC_TIMER_0;
static constexpr ledc_channel_t PWM_CHANNEL = LEDC_CHANNEL_0;
static constexpr uint32_t PWM_FREQ_HZ = 200000;          // 200 kHz excitation
static constexpr ledc_timer_bit_t PWM_RES = LEDC_TIMER_8_BIT;
static constexpr uint32_t PWM_DUTY_ON = 173;             // ~68% of 255
static constexpr uint32_t PWM_SETTLE_MS = 120;           // let RC probe settle

esp_err_t Hardware::init() {
    load_calibration_();

    ESP_ERROR_CHECK(init_rf_switch_());
    ESP_ERROR_CHECK(init_leds_());
    ESP_ERROR_CHECK(init_pwm_());
    ESP_ERROR_CHECK(init_adc_());
    ESP_ERROR_CHECK(init_button_());

    ESP_LOGI(TAG, "Hardware initialized (cal dry=%d mV, wet=%d mV)", cal_.dry_mv, cal_.wet_mv);
    return ESP_OK;
}

esp_err_t Hardware::init_rf_switch_() {
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = (1ULL << PIN_RF_SWITCH_PWR) | (1ULL << PIN_RF_ANT_SELECT);
    cfg.mode = GPIO_MODE_OUTPUT;
    cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_DISABLE;
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) return err;

    // Enable XIAO ESP32-C6 RF switch and select antenna
    gpio_set_level((gpio_num_t)PIN_RF_SWITCH_PWR, 0);
    gpio_set_level((gpio_num_t)PIN_RF_ANT_SELECT, 1);
    return ESP_OK;
}

esp_err_t Hardware::init_leds_() {
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = (1ULL << PIN_LED_YELLOW) | (1ULL << PIN_LED_GREEN) | (1ULL << PIN_LED_RED);
    cfg.mode = GPIO_MODE_OUTPUT;
    cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_DISABLE;
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) return err;

    set_leds(false, false, false);
    return ESP_OK;
}

esp_err_t Hardware::init_pwm_() {
    ledc_timer_config_t timer_cfg = {};
    timer_cfg.speed_mode = PWM_MODE;
    timer_cfg.duty_resolution = PWM_RES;
    timer_cfg.timer_num = PWM_TIMER;
    timer_cfg.freq_hz = PWM_FREQ_HZ;
    timer_cfg.clk_cfg = LEDC_AUTO_CLK;
    esp_err_t err = ledc_timer_config(&timer_cfg);
    if (err != ESP_OK) return err;

    ledc_channel_config_t ch_cfg = {};
    ch_cfg.gpio_num = PIN_PROBE_PWM;
    ch_cfg.speed_mode = PWM_MODE;
    ch_cfg.channel = PWM_CHANNEL;
    ch_cfg.intr_type = LEDC_INTR_DISABLE;
    ch_cfg.timer_sel = PWM_TIMER;
    ch_cfg.duty = 0;  // Start OFF to save AA battery
    ch_cfg.hpoint = 0;
    return ledc_channel_config(&ch_cfg);
}

esp_err_t Hardware::init_adc_() {
    adc_oneshot_unit_init_cfg_t unit_cfg = {};
    unit_cfg.unit_id = ADC_UNIT_1;
    unit_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
    adc_oneshot_unit_handle_t handle = nullptr;
    esp_err_t err = adc_oneshot_new_unit(&unit_cfg, &handle);
    if (err != ESP_OK) return err;
    adc_handle_ = handle;

    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.atten = ADC_ATTEN_DB_12;
    chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;

    // GPIO0 = ADC1_CH0 (Battery), GPIO1 = ADC1_CH1 (Soil)
    ESP_ERROR_CHECK(adc_oneshot_config_channel(handle, ADC_CHANNEL_0, &chan_cfg));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(handle, ADC_CHANNEL_1, &chan_cfg));

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_bat = {
        .unit_id = ADC_UNIT_1,
        .chan = ADC_CHANNEL_0,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_bat, (adc_cali_handle_t *)&adc_cali_bat_) == ESP_OK) {
        has_cali_bat_ = true;
    }

    adc_cali_curve_fitting_config_t cali_soil = {
        .unit_id = ADC_UNIT_1,
        .chan = ADC_CHANNEL_1,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_soil, (adc_cali_handle_t *)&adc_cali_soil_) == ESP_OK) {
        has_cali_soil_ = true;
    }
#endif
    return ESP_OK;
}

esp_err_t Hardware::init_button_() {
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = (1ULL << PIN_BUTTON);
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_DISABLE;
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) return err;

    xTaskCreate(&Hardware::button_task_trampoline_, "soil_btn", 4096, this, 4, nullptr);
    return ESP_OK;
}

void Hardware::load_calibration_() {
    nvs_handle_t nvs;
    if (nvs_open(NVS_NS, NVS_READONLY, &nvs) != ESP_OK) {
        return;
    }
    int32_t dry = DEFAULT_DRY_MV;
    int32_t wet = DEFAULT_WET_MV;
    if (nvs_get_i32(nvs, NVS_KEY_DRY, &dry) == ESP_OK &&
        nvs_get_i32(nvs, NVS_KEY_WET, &wet) == ESP_OK &&
        dry > wet) {
        cal_.dry_mv = (int)dry;
        cal_.wet_mv = (int)wet;
    }
    nvs_close(nvs);
}

esp_err_t Hardware::save_calibration(int dry_mv, int wet_mv) {
    if (dry_mv <= wet_mv) {
        ESP_LOGW(TAG, "Ignoring invalid calibration (dry=%d <= wet=%d)", dry_mv, wet_mv);
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;

    err = nvs_set_i32(nvs, NVS_KEY_DRY, dry_mv);
    if (err == ESP_OK) err = nvs_set_i32(nvs, NVS_KEY_WET, wet_mv);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);

    if (err == ESP_OK) {
        cal_.dry_mv = dry_mv;
        cal_.wet_mv = wet_mv;
        ESP_LOGI(TAG, "Saved calibration: dry=%d mV, wet=%d mV", dry_mv, wet_mv);
    }
    return err;
}

void Hardware::set_probe_pwm_(bool enable) {
    ledc_set_duty(PWM_MODE, PWM_CHANNEL, enable ? PWM_DUTY_ON : 0);
    ledc_update_duty(PWM_MODE, PWM_CHANNEL);
}

int Hardware::read_adc_mv_avg_(int channel, int samples, int delay_ms) {
    auto handle = static_cast<adc_oneshot_unit_handle_t>(adc_handle_);
    auto cali = static_cast<adc_cali_handle_t>(channel == ADC_CHANNEL_1 ? adc_cali_soil_ : adc_cali_bat_);
    bool has_cali = (channel == ADC_CHANNEL_1) ? has_cali_soil_ : has_cali_bat_;

    int64_t sum = 0;
    int good = 0;
    for (int i = 0; i < samples; ++i) {
        int raw = 0;
        if (adc_oneshot_read(handle, (adc_channel_t)channel, &raw) == ESP_OK) {
            int mv = 0;
            if (has_cali && adc_cali_raw_to_voltage(cali, raw, &mv) == ESP_OK) {
                sum += mv;
            } else {
                // Fallback linear scaling for 12 dB attenuation (~3300 mV full scale)
                sum += (raw * 3300) / 4095;
            }
            good++;
        }
        if (delay_ms > 0 && i + 1 < samples) {
            vTaskDelay(pdMS_TO_TICKS(delay_ms));
        }
    }
    return good > 0 ? (int)(sum / good) : 0;
}

uint8_t Hardware::mv_to_moisture_pct_(int mv) const {
    if (cal_.dry_mv <= cal_.wet_mv) return 0;
    float frac = (float)(cal_.dry_mv - mv) / (float)(cal_.dry_mv - cal_.wet_mv);
    frac = std::clamp(frac, 0.0f, 1.0f);
    return (uint8_t)std::lround(frac * 100.0f);
}

MoistureStatus Hardware::pct_to_status_(uint8_t pct) const {
    if (pct <= 23) return MoistureStatus::Dry;
    if (pct < 58) return MoistureStatus::AlmostDry;
    return MoistureStatus::Normal;
}

uint8_t Hardware::mv_to_battery_pct_(int mv) {
    if (mv <= BAT_EMPTY_MV) return 0;
    if (mv >= BAT_FULL_MV) return 100;
    float frac = (float)(mv - BAT_EMPTY_MV) / (float)(BAT_FULL_MV - BAT_EMPTY_MV);
    return (uint8_t)std::lround(frac * 100.0f);
}

Measurement Hardware::sample() {
    // Enable 200 kHz excitation only while sampling, then turn OFF for AA battery life
    set_probe_pwm_(true);
    vTaskDelay(pdMS_TO_TICKS(PWM_SETTLE_MS));

    int soil_mv = read_adc_mv_avg_(ADC_CHANNEL_1, 10, 15);
    set_probe_pwm_(false);

    int bat_mv = read_adc_mv_avg_(ADC_CHANNEL_0, 6, 5);

    Measurement m = {};
    m.soil_mv = soil_mv;
    m.moisture_pct = mv_to_moisture_pct_(soil_mv);
    m.status = pct_to_status_(m.moisture_pct);
    m.battery_mv = bat_mv;
    m.battery_pct = mv_to_battery_pct_(bat_mv);

    ESP_LOGI(TAG, "Sample: soil=%d mV (%u%%), battery=%d mV (%u%%)",
             m.soil_mv, m.moisture_pct, m.battery_mv, m.battery_pct);
    return m;
}

void Hardware::set_leds(bool red, bool yellow, bool green) {
    gpio_set_level((gpio_num_t)PIN_LED_RED, red ? 1 : 0);
    gpio_set_level((gpio_num_t)PIN_LED_YELLOW, yellow ? 1 : 0);
    gpio_set_level((gpio_num_t)PIN_LED_GREEN, green ? 1 : 0);
}

void Hardware::blink_led(int gpio, int count, int on_ms, int off_ms) {
    for (int i = 0; i < count; ++i) {
        gpio_set_level((gpio_num_t)gpio, 1);
        vTaskDelay(pdMS_TO_TICKS(on_ms));
        gpio_set_level((gpio_num_t)gpio, 0);
        if (i + 1 < count) {
            vTaskDelay(pdMS_TO_TICKS(off_ms));
        }
    }
}

void Hardware::flash_status(MoistureStatus status) {
    switch (status) {
        case MoistureStatus::Dry:
            blink_led(PIN_LED_RED, 1, 700, 100);
            break;
        case MoistureStatus::AlmostDry:
            blink_led(PIN_LED_YELLOW, 1, 700, 100);
            break;
        case MoistureStatus::Normal:
            blink_led(PIN_LED_GREEN, 1, 700, 100);
            break;
    }
}

bool Hardware::run_calibration_wizard() {
    ESP_LOGI(TAG, "Calibration wizard started: keep probe DRY in air");
    set_probe_pwm_(true);
    blink_led(PIN_LED_RED, 10, 500, 500);
    int dry_mv = read_adc_mv_avg_(ADC_CHANNEL_1, 16, 50);
    ESP_LOGI(TAG, "Captured dry_mv = %d mV", dry_mv);

    vTaskDelay(pdMS_TO_TICKS(3000));

    ESP_LOGI(TAG, "Calibration wizard: place probe in WATER for WET sample");
    blink_led(PIN_LED_GREEN, 10, 500, 500);
    int wet_mv = read_adc_mv_avg_(ADC_CHANNEL_1, 16, 50);
    set_probe_pwm_(false);
    ESP_LOGI(TAG, "Captured wet_mv = %d mV", wet_mv);

    if (save_calibration(dry_mv, wet_mv) == ESP_OK) {
        blink_led(PIN_LED_GREEN, 5, 150, 150);
        return true;
    }
    blink_led(PIN_LED_RED, 5, 150, 150);
    return false;
}

void Hardware::set_callbacks(ButtonCallback on_single_press,
                             ButtonCallback on_triple_press,
                             ButtonCallback on_factory_reset) {
    on_single_press_ = std::move(on_single_press);
    on_triple_press_ = std::move(on_triple_press);
    on_factory_reset_ = std::move(on_factory_reset);
}

void Hardware::button_task_trampoline_(void *arg) {
    static_cast<Hardware *>(arg)->button_task_();
}

void Hardware::button_task_() {
    int press_count = 0;
    TickType_t last_release = 0;
    const TickType_t multi_press_window = pdMS_TO_TICKS(900);
    const TickType_t reset_hold = pdMS_TO_TICKS(5000);

    while (true) {
        if (gpio_get_level((gpio_num_t)PIN_BUTTON) == 0) {
            TickType_t press_start = xTaskGetTickCount();
            bool reset_fired = false;

            while (gpio_get_level((gpio_num_t)PIN_BUTTON) == 0) {
                if (!reset_fired && (xTaskGetTickCount() - press_start) >= reset_hold) {
                    reset_fired = true;
                    ESP_LOGW(TAG, "5s button hold: factory reset triggered");
                    blink_led(PIN_LED_RED, 5, 120, 120);
                    if (on_factory_reset_) on_factory_reset_();
                }
                vTaskDelay(pdMS_TO_TICKS(25));
            }

            if (!reset_fired) {
                press_count++;
                last_release = xTaskGetTickCount();
            } else {
                press_count = 0;
            }
            vTaskDelay(pdMS_TO_TICKS(40));  // debounce
        }

        if (press_count > 0 && (xTaskGetTickCount() - last_release) >= multi_press_window) {
            int count = press_count;
            press_count = 0;
            if (count == 1 && on_single_press_) {
                on_single_press_();
            } else if (count >= 3 && on_triple_press_) {
                on_triple_press_();
            }
        }

        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

}  // namespace xiao_soil
