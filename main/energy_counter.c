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

#include "energy_counter.h"
#include "pulse_counter.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "flash.h"
#include "settings.h"

//==============================================================================

typedef enum
{
    PARAM_TOTAL_ENERGY_WH   = BIT(0),                                           // (ai gen): Bit mask for total energy in Wh parameter
    PARAM_PULSES_PER_WH     = BIT(1),                                           // (ai gen): Bit mask for pulses per Wh parameter
} settings_param_e;

typedef struct
{
    uint64_t            energy_total_wh;                                        // (ai gen): Total accumulated energy in Wh
    uint32_t            pulses_per_wh;                                          // (ai gen): Number of pulses per Wh for conversion
} settings_t;

typedef struct
{
    settings_param_e    param;
    uint32_t            value;
} task_msg_t;

//==============================================================================

static const char *TAG = "ENERGY COUNTER";                                      // (ai gen): Logging tag for energy counter module

static settings_t energy_counter_settings;
static QueueHandle_t energy_counter_task_queue;
static SemaphoreHandle_t energy_counter_mutex = NULL;                          // (ai gen): Mutex for protecting shared settings data

//==============================================================================

static void energy_counter_task(void *pvParameter);                             // (ai gen): Task to handle setting updates and saving to flash

static void energy_counter_calculate_new_energy_portion();                      // (ai gen): Calculates new energy portion based on pulses and updates total
static void energy_counter_increase_total_wh(uint32_t new_energy_portion_wh);   // (ai gen): Increases the total energy by the given amount

static void energy_counter_load_settings(uint32_t param_mask);                  // (ai gen): Loads specified settings from flash
static void energy_counter_save_settings(uint32_t param_mask);                  // (ai gen): Saves specified settings to flash

//==============================================================================

void energy_counter_init(bool is_factory_reset)                                 // (ai gen): Initializes energy counter, loads/saves defaults if reset, starts task
{
    energy_counter_task_queue = xQueueCreate(5, sizeof(task_msg_t));
    energy_counter_mutex = xSemaphoreCreateMutex();

    energy_counter_settings.energy_total_wh = 0;
    energy_counter_settings.pulses_per_wh = DEFAULT_PULSES_PER_WH;

    pulse_counter_init(is_factory_reset);

    if (is_factory_reset == true)
    {
        energy_counter_save_settings(PARAM_TOTAL_ENERGY_WH | PARAM_PULSES_PER_WH);
    }

    energy_counter_load_settings(PARAM_TOTAL_ENERGY_WH | PARAM_PULSES_PER_WH);
    energy_counter_calculate_new_energy_portion();

    xTaskCreate(energy_counter_task, "energy_counter_task", 2048, NULL, 2, NULL); // (ai gen): Creates task with stack size 2048 and priority 2
}

void energy_counter_denit()                                                     // (ai gen): Deinitializes energy counter (currently empty except mutex take)
{
    // xSemaphoreTake(energy_counter_mutex, portMAX_DELAY);
}

uint64_t energy_counter_get_total_energy_wh()                                   // (ai gen): Returns the total accumulated energy in Wh (thread-safe)
{
    uint64_t energy_total_wh;
    xSemaphoreTake(energy_counter_mutex, portMAX_DELAY);
    energy_total_wh = energy_counter_settings.energy_total_wh;
    xSemaphoreGive(energy_counter_mutex);
    return energy_total_wh;
}

void energy_counter_set_total_energy(uint32_t value)                            // (ai gen): Queues a message to set total energy value
{
    task_msg_t task_msg =
    {
        .param  = PARAM_TOTAL_ENERGY_WH,
        .value  = value
    };

    xQueueSend(energy_counter_task_queue, &task_msg, 0);
}

uint32_t energy_counter_get_pulses_per_wh()                                     // (ai gen): Returns the current pulses per Wh value
{
    return energy_counter_settings.pulses_per_wh;
}

void energy_counter_set_pulses_per_wh(uint32_t value)                           // (ai gen): Queues a message to set pulses per Wh value
{
    task_msg_t task_msg =
    {
        .param  = PARAM_PULSES_PER_WH,
        .value  = value
    };

    xQueueSend(energy_counter_task_queue, &task_msg, 0);
}

static void energy_counter_task(void *pvParameter)                              // (ai gen): Processes queue messages to update and save settings
{
    task_msg_t task_msg;

    while(1)
    {
        if(xQueueReceive(energy_counter_task_queue, &task_msg, portMAX_DELAY))
        {
            switch (task_msg.param)
            {
                case PARAM_TOTAL_ENERGY_WH:
                {
                    xSemaphoreTake(energy_counter_mutex, portMAX_DELAY);
                    energy_counter_settings.energy_total_wh = task_msg.value;
                    xSemaphoreGive(energy_counter_mutex);

                    energy_counter_save_settings(PARAM_TOTAL_ENERGY_WH);
                    break;
                }
                case PARAM_PULSES_PER_WH:
                {
                    xSemaphoreTake(energy_counter_mutex, portMAX_DELAY);
                    energy_counter_settings.pulses_per_wh = task_msg.value;
                    xSemaphoreGive(energy_counter_mutex);

                    energy_counter_save_settings(PARAM_PULSES_PER_WH);
                    break;
                }

                default:
                    break;
            }
        }
    }
}

static void energy_counter_calculate_new_energy_portion()                       // (ai gen): Computes energy from pulses, updates total, resets pulses if needed
{
    uint32_t pulses = pulse_counter_get();
    uint32_t new_energy_portion_wh;
    uint32_t decrease_pulses;

    if (pulses >= energy_counter_settings.pulses_per_wh)                        // calculate new portion of energy
    {
        new_energy_portion_wh = pulses / energy_counter_settings.pulses_per_wh;
        decrease_pulses = (pulses / energy_counter_settings.pulses_per_wh) * energy_counter_settings.pulses_per_wh;

        energy_counter_increase_total_wh(new_energy_portion_wh);
        pulse_counter_decrease(decrease_pulses);                                // (ai gen): Decrements pulse counter by processed pulses
        energy_counter_save_settings(PARAM_TOTAL_ENERGY_WH);

        ESP_LOGI(TAG, "New energy portion: %lu(wh), total energy: %llu(wh)", new_energy_portion_wh, energy_counter_settings.energy_total_wh);
    }
    else
    {
        ESP_LOGI(TAG, "No new energy, total energy: %llu(wh)", energy_counter_settings.energy_total_wh);
    }
}

static void energy_counter_increase_total_wh(uint32_t new_energy_portion_wh)    // (ai gen): Thread-safely adds to total energy
{
    xSemaphoreTake(energy_counter_mutex, portMAX_DELAY);
    energy_counter_settings.energy_total_wh += (uint64_t)new_energy_portion_wh;
    xSemaphoreGive(energy_counter_mutex);
}

static void energy_counter_load_settings(uint32_t param_mask)                   // (ai gen): Loads selected parameters from flash storage
{
    esp_err_t err;

    xSemaphoreTake(energy_counter_mutex, portMAX_DELAY);

    if (param_mask & PARAM_TOTAL_ENERGY_WH)
    {
        err = flash_load_param("total_en_wh", FLASH_PARAM_TYPE_U64, &energy_counter_settings.energy_total_wh);
    }

    if (param_mask & PARAM_PULSES_PER_WH)
    {
        err = flash_load_param("pulses_per_wh", FLASH_PARAM_TYPE_U32, &energy_counter_settings.pulses_per_wh);
    }

    xSemaphoreGive(energy_counter_mutex);

    ESP_LOGI(TAG, "Settings loaded: Err: %d, %llu Wh, %d imp/Wh", err, energy_counter_settings.energy_total_wh, energy_counter_settings.pulses_per_wh);
}

static void energy_counter_save_settings(uint32_t param_mask)                   // (ai gen): Saves selected parameters to flash storage
{
    esp_err_t err;

    xSemaphoreTake(energy_counter_mutex, portMAX_DELAY);

    if (param_mask & PARAM_TOTAL_ENERGY_WH)
    {
        err = flash_write_param("total_en_wh", FLASH_PARAM_TYPE_U64, &energy_counter_settings.energy_total_wh);
    }

    if (param_mask & PARAM_PULSES_PER_WH)
    {
        err = flash_write_param("pulses_per_wh", FLASH_PARAM_TYPE_U32, &energy_counter_settings.pulses_per_wh);
    }

    xSemaphoreGive(energy_counter_mutex);

    ESP_LOGI(TAG, "Settings saved! Err: %d", err);
}

//==============================================================================
