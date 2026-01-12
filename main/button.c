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

#include "button.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_log.h"
#include "driver/gpio.h"

//==============================================================================

#define BOOT_BUTTON_GPIO            (9)                                          // (ai gen): Default Boot button for most ESP32 boards

#define TASK_SLEEP_PERIOD_MS        (50)                                         // (ai gen): Polling interval for debouncing and timing
#define CALC_HOLD_SECONDS(hold_ms)  (hold_ms / 1000)

//==============================================================================

static const char *TAG = "BUTTON";

static button_callback_t button_callback = NULL;

//==============================================================================

static void button_task(void *pvParameter);

//==============================================================================

void button_init(button_callback_t callback)
{
    button_callback = callback;

    gpio_config_t io_conf =
    {
        .pin_bit_mask = (1ULL << BOOT_BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    gpio_config(&io_conf);
    xTaskCreate(button_task, "button_task", 2048, NULL, 10, NULL);               // (ai gen): Dedicated task for button state polling
}

void button_deinit()
{
    gpio_reset_pin(BOOT_BUTTON_GPIO);
}

static void button_task(void *pvParameter)
{
    bool is_pressed = false;
    uint32_t press_counter = 0;
    uint32_t hold_sec = 0, last_hold_value = 0;

    while (1)
    {
        if (gpio_get_level(BOOT_BUTTON_GPIO) == 0)                               // (ai gen): Check if button is pulled to GND
        {
            if (is_pressed == false)
            {
                if (button_callback != NULL)
                {
                    button_callback(BUTTON_PRESSED, 0);
                }

                is_pressed = true;
                press_counter = 0;
                hold_sec = 0;
                last_hold_value = 0;

                ESP_LOGI(TAG, "Button pressed...");
            }
            else
            {
                if (hold_sec != last_hold_value)                                 // (ai gen): Only trigger HOLD event when full second passes
                {
                    if (button_callback != NULL)
                    {
                        button_callback(BUTTON_HOLD, hold_sec);
                    }

                    last_hold_value = hold_sec;
                    ESP_LOGI(TAG, "Button holded: %ds", hold_sec);
                }
            }
        }
        else
        {
            if (is_pressed)
            {
                if (button_callback != NULL)
                {
                    button_callback(BUTTON_RELEASED, hold_sec);
                }

                is_pressed = false;
                ESP_LOGI(TAG, "Button released: %ds", hold_sec);
            }
        }

        if (is_pressed)
        {
            press_counter += TASK_SLEEP_PERIOD_MS;
            hold_sec = CALC_HOLD_SECONDS(press_counter);
        }

        vTaskDelay(pdMS_TO_TICKS(TASK_SLEEP_PERIOD_MS));
    }
}

//==============================================================================
