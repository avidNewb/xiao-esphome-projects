#include <cstdint>
#include <cstring>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include <esp_matter.h>
#include <esp_matter_cluster.h>
#include <esp_matter_core.h>
#include <esp_matter_endpoint.h>

#include <esp_openthread_types.h>
#include <platform/CHIPDeviceLayer.h>
#include <platform/ESP32/OpenthreadLauncher.h>

#include "xiao_soil_hw.h"

using namespace esp_matter;
using namespace esp_matter::attribute;
using namespace esp_matter::endpoint;
using namespace esp_matter::cluster;
using namespace chip::app::Clusters;

static const char *TAG = "xiao_soil_matter";

// Adaptive reporting intervals for AA battery life
static constexpr uint64_t REPORT_INTERVAL_DRY_US = 15ULL * 60ULL * 1000000ULL;          // 15 min
static constexpr uint64_t REPORT_INTERVAL_ALMOST_DRY_US = 60ULL * 60ULL * 1000000ULL;   // 1 hour
static constexpr uint64_t REPORT_INTERVAL_NORMAL_US = 4ULL * 60ULL * 60ULL * 1000000ULL; // 4 hours

static xiao_soil::Hardware g_hw;
static uint16_t g_soil_endpoint_id = 0;
static esp_timer_handle_t g_report_timer = nullptr;

static void update_matter_attributes(const xiao_soil::Measurement &m) {
    // Matter 1.5 Soil Measurement cluster (0x0430) -> SoilMoistureMeasuredValue (0x0001)
    // Whole percentage 0..100 (Nullable<uint8_t>)
    esp_matter_attr_val_t soil_val = esp_matter_nullable_uint8(m.moisture_pct);
    attribute::update(g_soil_endpoint_id, SoilMeasurement::Id,
                      SoilMeasurement::Attributes::SoilMoistureMeasuredValue::Id, &soil_val);

    // Power Source cluster (0x002F) on Root Node (Endpoint 0)
    // BatPercentRemaining uses 0.5% units (0..200)
    esp_matter_attr_val_t bat_pct_val = esp_matter_nullable_uint8(m.battery_pct * 2);
    attribute::update(0, PowerSource::Id, PowerSource::Attributes::BatPercentRemaining::Id, &bat_pct_val);

    esp_matter_attr_val_t bat_mv_val = esp_matter_nullable_uint32(m.battery_mv);
    attribute::update(0, PowerSource::Id, PowerSource::Attributes::BatVoltage::Id, &bat_mv_val);
}

static void schedule_next_report(xiao_soil::MoistureStatus status) {
    if (!g_report_timer) return;
    esp_timer_stop(g_report_timer);

    uint64_t interval_us = REPORT_INTERVAL_NORMAL_US;
    if (status == xiao_soil::MoistureStatus::Dry) {
        interval_us = REPORT_INTERVAL_DRY_US;
    } else if (status == xiao_soil::MoistureStatus::AlmostDry) {
        interval_us = REPORT_INTERVAL_ALMOST_DRY_US;
    }
    ESP_ERROR_CHECK(esp_timer_start_once(g_report_timer, interval_us));
}

static void take_and_report_measurement(bool flash_led) {
    auto m = g_hw.sample();
    update_matter_attributes(m);
    if (flash_led) {
        g_hw.flash_status(m.status);
    }
    schedule_next_report(m.status);
}

static void report_timer_cb(void *arg) {
    take_and_report_measurement(false);
}

static esp_err_t app_identification_cb(identification::callback_type_t type, uint16_t endpoint_id,
                                       uint8_t effect_id, uint8_t effect_variant, void *priv_data) {
    if (type == identification::START) {
        g_hw.blink_led(xiao_soil::PIN_LED_GREEN, 3, 150, 150);
    }
    return ESP_OK;
}

static esp_err_t app_attribute_update_cb(attribute::callback_type_t type, uint16_t endpoint_id,
                                         uint32_t cluster_id, uint32_t attribute_id,
                                         esp_matter_attr_val_t *val, void *priv_data) {
    return ESP_OK;
}

static void app_event_cb(const ChipDeviceEvent *event, intptr_t arg) {
    switch (event->Type) {
        case chip::DeviceLayer::DeviceEventType::kCommissioningComplete:
            ESP_LOGI(TAG, "Matter commissioning complete");
            g_hw.blink_led(xiao_soil::PIN_LED_GREEN, 3, 150, 150);
            take_and_report_measurement(false);
            break;
        case chip::DeviceLayer::DeviceEventType::kCHIPoBLEAdvertisingChange:
            ESP_LOGI(TAG, "BLE advertising state changed: %d", event->CHIPoBLEAdvertisingChange.Result);
            break;
        default:
            break;
    }
}

static void configure_power_management() {
#if CONFIG_PM_ENABLE
    esp_pm_config_t pm_cfg = {
        .max_freq_mhz = 160,
        .min_freq_mhz = 40,
        .light_sleep_enable = true,
    };
    esp_err_t err = esp_pm_configure(&pm_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Power management config failed: %s", esp_err_to_name(err));
    }
#endif
}

static esp_openthread_platform_config_t get_ot_platform_config() {
    esp_openthread_platform_config_t cfg = {};
    cfg.radio_config.radio_mode = RADIO_MODE_NATIVE;
    cfg.host_config.host_connection_mode = HOST_CONNECTION_MODE_NONE;
    cfg.port_config.storage_partition_name = "nvs";
    cfg.port_config.netif_queue_size = 10;
    cfg.port_config.task_queue_size = 10;
    return cfg;
}

extern "C" void app_main() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    configure_power_management();
    ESP_ERROR_CHECK(g_hw.init());

    g_hw.set_callbacks(
        []() { take_and_report_measurement(true); },
        []() {
            if (g_hw.run_calibration_wizard()) {
                take_and_report_measurement(true);
            }
        },
        []() { esp_matter::factory_reset(); });

    // Create Matter Root Node (Endpoint 0)
    node::config_t node_cfg = {};
    node_t *node = node::create(&node_cfg, app_attribute_update_cb, app_identification_cb);
    if (!node) {
        ESP_LOGE(TAG, "Failed to create Matter node");
        return;
    }

    // Add Power Source cluster (0x002F) on Root Node for single AA battery reporting
    endpoint_t *root_ep = endpoint::get(node, 0);
    cluster::power_source::config_t ps_cfg;
    ps_cfg.status = static_cast<uint8_t>(PowerSource::PowerSourceStatusEnum::kActive);
    ps_cfg.order = 0;
    strcpy(ps_cfg.description, "AA Battery");
    ps_cfg.feature_flags = cluster::power_source::feature::battery::get_id();
    ps_cfg.features.battery.bat_charge_level = static_cast<uint8_t>(PowerSource::BatChargeLevelEnum::kOk);
    ps_cfg.features.battery.bat_replacement_needed = false;
    ps_cfg.features.battery.bat_replaceability = static_cast<uint8_t>(PowerSource::BatReplaceabilityEnum::kUserReplaceable);
    cluster_t *ps_cluster = cluster::power_source::create(root_ep, &ps_cfg, CLUSTER_FLAG_SERVER);
    if (ps_cluster) {
        cluster::power_source::attribute::create_bat_percent_remaining(
            ps_cluster, nullable<uint8_t>(200), nullable<uint8_t>(0), nullable<uint8_t>(200));
        cluster::power_source::attribute::create_bat_voltage(
            ps_cluster, nullable<uint32_t>(1500), nullable<uint32_t>(0), nullable<uint32_t>(3000));
    }

    // Create Matter 1.5 Soil Sensor endpoint (0x0045) with Soil Measurement cluster (0x0430)
    endpoint::soil_sensor::config_t soil_cfg;
    endpoint_t *soil_ep = endpoint::soil_sensor::create(node, &soil_cfg, ENDPOINT_FLAG_NONE, nullptr);
    if (!soil_ep) {
        ESP_LOGE(TAG, "Failed to create Matter Soil Sensor endpoint");
        return;
    }
    g_soil_endpoint_id = endpoint::get_id(soil_ep);
    ESP_LOGI(TAG, "Soil Sensor endpoint created with id=%u", g_soil_endpoint_id);

    // Configure native OpenThread radio for Thread SED
    esp_openthread_platform_config_t ot_cfg = get_ot_platform_config();
    ESP_ERROR_CHECK(set_openthread_platform_config(&ot_cfg));

    // Start Matter stack
    err = esp_matter::start(app_event_cb);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_matter::start failed: %s", esp_err_to_name(err));
        return;
    }

    // Create periodic adaptive reporting timer
    esp_timer_create_args_t timer_args = {};
    timer_args.callback = &report_timer_cb;
    timer_args.name = "soil_report";
    ESP_ERROR_CHECK(esp_timer_create(&timer_args, &g_report_timer));

    // Initial measurement
    take_and_report_measurement(false);
}
