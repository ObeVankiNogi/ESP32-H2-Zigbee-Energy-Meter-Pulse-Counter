/*
 * SPDX-FileCopyrightText: 2026 ObeVankiNogi
 *
 * SPDX-License-Identifier: MIT
 *
 * Zigbee Energy Meter Pulse Counter Project
 *
 * This software is licensed under the MIT License.
 */

//==============================================================================

#include "battery.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_adc/adc_oneshot.h"

//==============================================================================

#define BATTERY_ADC_CHANNEL     ADC_CHANNEL_0
#define ADC_VOLTAGE_COEFF_MV    (1.00)                                           // (ai gen): Scaling factor to convert raw ADC bits to millivolts

//==============================================================================

static const char *TAG = "BATTERY";

static adc_oneshot_unit_handle_t battery_adc_handle;                            // global handler for ADC One-shot
static uint16_t battery_voltage_mv = 0;
static uint8_t battery_percentage = 0;

//==============================================================================

static void battery_make_measurement();

//==============================================================================

void battery_init()
{
    adc_oneshot_unit_init_cfg_t init_config =
    {
        .unit_id = ADC_UNIT_1,
        .clk_src = ADC_DIGI_CLK_SRC_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config, &battery_adc_handle));

    adc_oneshot_chan_cfg_t config =
    {
        .atten = ADC_ATTEN_DB_12,                                                // (ai gen): 12dB attenuation allows measuring higher voltages
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };

    ESP_ERROR_CHECK(adc_oneshot_config_channel(battery_adc_handle, BATTERY_ADC_CHANNEL, &config));
    ESP_LOGI(TAG, "ADC One-shot inited on GPIO %d.", BATTERY_ADC_CHANNEL);

    battery_make_measurement();                                                  // (ai gen): Perform initial reading immediately after setup
}

void battery_deinit()
{

}

uint16_t battery_get_voltage_mv()
{
    return battery_voltage_mv;
}

uint8_t battery_get_percentage()
{
    return battery_percentage;
}

static void battery_make_measurement()
{
    int raw_value = 0;
    esp_err_t err;

    if ((err = adc_oneshot_read(battery_adc_handle, BATTERY_ADC_CHANNEL, &raw_value)) != ESP_OK)
    {
        ESP_LOGE(TAG, "ADC Read error: %s", esp_err_to_name(err));
    }

    battery_voltage_mv = (uint16_t)(raw_value * ADC_VOLTAGE_COEFF_MV);           // (ai gen): Convert digital numeric value to voltage units
    ESP_LOGI(TAG, "Battery: RAW=%d, mV=%d", raw_value, battery_voltage_mv);
}

//==============================================================================
