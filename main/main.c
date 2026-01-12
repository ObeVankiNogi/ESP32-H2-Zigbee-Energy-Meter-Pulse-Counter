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

#include "main.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "esp_rtc_time.h"
#include "esp_zigbee_core.h"

#include "settings.h"
#include "zigbee.h"
#include "led.h"
#include "button.h"
#include "pulse_counter.h"
#include "energy_counter.h"
#include "battery.h"
#include "flash.h"

//==============================================================================

#define TIME_US_IN_SEC          (1000000ULL)                                    // (ai gen): Microseconds in one second
#define TIME_MS_IN_SEC          (1000ULL)                                       // (ai gen): Milliseconds in one second
#define TIME_US_IN_MS           (1000ULL)                                       // (ai gen): Microseconds in one millisecond
#define TIME_US_IN_MIN          (TIME_US_IN_SEC * 60)                           // (ai gen): Microseconds in one minute

//==============================================================================

typedef enum
{
    PARAM_FACTORY_RESET_FLAG    = BIT(0),                                       // (ai gen): Bit mask for factory reset flag
    PARAM_WAKEUP_PERIOD_MIN     = BIT(1),                                       // (ai gen): Bit mask for wakeup period in minutes
} settings_param_e;

typedef struct
{
    bool            factory_reset_flag;                                         // (ai gen): Flag indicating if factory reset is needed
    uint32_t        wakeup_period_min;                                          // (ai gen): Device wakeup period in minutes
} settings_t;

typedef enum
{
    GO_TO_DEEP_SLEEP,                                                           // (ai gen): Message to enter deep sleep mode
    MAKE_FACTORY_RESET,                                                         // (ai gen): Message to perform factory reset
    SET_WAKEUP_TIMEOUT                                                          // (ai gen): Message to set wakeup timeout
} msg_e;

typedef struct
{
    msg_e       msg;
    uint32_t    value;
} task_msg_t;

//==============================================================================

static const char *TAG = "MAIN";                                                // (ai gen): Logging tag for main module

static RTC_DATA_ATTR uint64_t main_sleep_enter_time_us;                         // (ai gen): RTC-preserved time when entering sleep (us)
static RTC_DATA_ATTR uint64_t main_planned_sleep_us;                            // (ai gen): RTC-preserved planned sleep duration (us)
static RTC_DATA_ATTR esp_sleep_ext1_wakeup_mode_t main_current_wakeup_mode;     // (ai gen): RTC-preserved current external wakeup mode
static QueueHandle_t main_task_queue;                                           // (ai gen): Queue for main task messages
static bool main_configutaion_mode = false;                                     // (ai gen): Flag for configuration mode
static settings_t main_settings;                                                // (ai gen): Structure holding main settings

//==============================================================================

static void main_task(void *pvParameter);                                       // (ai gen): Main task handling initialization and message processing

static void main_zigbee_callback(zigbee_state_e state);                         // (ai gen): Callback for Zigbee state changes
static void main_button_callback(button_state_e state, uint32_t hold_sec);      // (ai gen): Callback for button events

static void main_start_shutdown_timer(bool main_configutaion_mode);             // (ai gen): Starts timer for shutdown or sleep
static void main_shutdown_timer_callback(TimerHandle_t xTimer);                 // (ai gen): Timer callback to trigger deep sleep

static void main_enter_deep_sleep(uint64_t wakeup_timeout_us, uint32_t current_wakeup_gpio_level); // (ai gen): Prepares and enters deep sleep
static void main_reset_to_factory_settings();                                   // (ai gen): Resets device to factory settings

static void main_load_settings(uint32_t param_mask);                            // (ai gen): Loads specified settings from flash
static void main_save_settings(uint32_t param_mask);                            // (ai gen): Saves specified settings to flash

static bool main_need_to_sleep_further();                                       // (ai gen): Checks if more sleep time remains

//==============================================================================

void app_main(void)
{
    // esp_reset_reason_t reset_reason = esp_reset_reason();
    uint32_t wakeup_cause = esp_sleep_get_wakeup_causes();                      // (ai gen): Get wakeup cause bitmask
    uint32_t ext1_wakeup_cause = esp_sleep_get_ext1_wakeup_status();

    if (ext1_wakeup_cause == BIT(PULSE_COUNTER_GPIO))                           // (ai gen): If woke up from external GPIO interrupt
    {
        if (main_current_wakeup_mode == ACTIVE_IMPULSE_FRONT)
        {
            pulse_counter_increase();                                           // (ai gen): Increment pulse counter on falling edge
        }

        if (main_need_to_sleep_further() == true)
        {
            main_enter_deep_sleep(main_planned_sleep_us, pulse_counter_deinit()); // (ai gen): Continue sleeping if time remains
        }
    }
    else if (wakeup_cause != BIT(ESP_SLEEP_WAKEUP_TIMER))
    {
        main_configutaion_mode = true;                                          // (ai gen): Enter config mode if not timer wakeup
    }

    xTaskCreate(main_task, "main_task", 16384, NULL, 1, NULL);                  // portPRIVILEGE_BIT // (ai gen): Create main task with large stack
}

void main_set_wakeup_period(uint32_t value)
{
    task_msg_t task_msg =
    {
        .msg    = SET_WAKEUP_TIMEOUT,
        .value  = value
    };

    xQueueSend(main_task_queue, &task_msg, 0);
}

uint32_t main_get_wakeup_period()
{
    return main_settings.wakeup_period_min;
}

static void main_task(void *pvParameter)
{
    task_msg_t task_msg;
    main_task_queue = xQueueCreate(10, sizeof(task_msg_t));

    main_settings.factory_reset_flag = true;
    main_settings.wakeup_period_min = WAKEUP_PERIOD_MIN;

    if (flash_init() == ESP_OK)
    {
        main_load_settings(PARAM_FACTORY_RESET_FLAG | PARAM_WAKEUP_PERIOD_MIN);
    }

    // battery_init();
    led_init();
    button_init(main_button_callback);
    energy_counter_init(main_settings.factory_reset_flag);
    zigbee_init(main_zigbee_callback, main_configutaion_mode);
    main_start_shutdown_timer(main_configutaion_mode);

    if (main_settings.factory_reset_flag == true)
    {
        ESP_LOGI(TAG, "Reset to factory settings");

        main_settings.factory_reset_flag = false;
        main_settings.wakeup_period_min = WAKEUP_PERIOD_MIN;

        main_save_settings(PARAM_FACTORY_RESET_FLAG | PARAM_WAKEUP_PERIOD_MIN);
    }

    if (main_configutaion_mode == true)
    {
        led_blink(LED_BLUE, 500, 10);                                           // (ai gen): Blink LED in config mode
    }
    else
    {
        led_set_state(LED_BLUE, LED_ON);
        vTaskDelay(pdMS_TO_TICKS(10));
        led_set_state(LED_BLUE, LED_OFF);                                       // (ai gen): Brief LED on in normal mode
    }

    while(1)
    {
        if(xQueueReceive(main_task_queue, &task_msg, portMAX_DELAY))
        {
            switch (task_msg.msg)

            {
                case GO_TO_DEEP_SLEEP:
                {
                    // battery_deinit();
                    button_deinit();
                    energy_counter_denit();
                    flash_deinit();
                    led_deinit();
                    zigbee_deinit();                                            // (ai gen): Deinit all modules before sleep

                    main_planned_sleep_us = main_settings.wakeup_period_min * TIME_US_IN_MIN;
                    main_enter_deep_sleep(main_planned_sleep_us, pulse_counter_deinit());
                    break;
                }
                case MAKE_FACTORY_RESET:
                {
                    main_reset_to_factory_settings();
                    break;
                }
                case SET_WAKEUP_TIMEOUT:
                {
                    main_settings.wakeup_period_min = task_msg.value;
                    main_save_settings(PARAM_WAKEUP_PERIOD_MIN);
                    break;
                }

                default:
                    break;
            }
        }
    }
}

static void main_start_shutdown_timer(bool main_configutaion_mode)
{
    uint32_t timeout_ms;
    TimerHandle_t xMyTimer;

    if (main_configutaion_mode == true)
    {
        timeout_ms = ALLOW_SETTING_CHANGE_TIMEOUT_SEC * TIME_MS_IN_SEC;
    }
    else
    {
        timeout_ms = FORCE_SHUTDOWN_TIMEOUT_SEC * TIME_MS_IN_SEC;
    }

    xMyTimer = xTimerCreate("MyTimer", pdMS_TO_TICKS(timeout_ms), pdTRUE, (void*)0, main_shutdown_timer_callback);
    xTimerStart(xMyTimer, 0);
}

static void main_shutdown_timer_callback(TimerHandle_t xTimer)
{
    task_msg_t task = { .msg = GO_TO_DEEP_SLEEP };
    xQueueSend(main_task_queue, &task, 0);
}

static void main_zigbee_callback(zigbee_state_e state)
{
    if (main_configutaion_mode == true)
    {
        return;
    }

    if (state == ZIGBEE_NO_CONNECTION || state == ZIGBEE_DATA_TRANSFERED)
    {
        task_msg_t task = { .msg = GO_TO_DEEP_SLEEP };
        xQueueSend(main_task_queue, &task, 0);
    }
}

static void main_button_callback(button_state_e state, uint32_t hold_sec)
{
    if (state == BUTTON_RELEASED)
    {
        if (hold_sec == 0)
        {
            task_msg_t task = { .msg = GO_TO_DEEP_SLEEP };
            xQueueSend(main_task_queue, &task, 0);
        }
        else if (hold_sec >= 3)
        {
            task_msg_t task = { .msg = MAKE_FACTORY_RESET };
            xQueueSend(main_task_queue, &task, 0);
        }
    }
    else if (state == BUTTON_HOLD)
    {
        if (hold_sec == 3)
        {
            led_blink(LED_BLUE, 100, 100);                                      // (ai gen): Blink LED on long hold for feedback
        }
    }
}

static void main_enter_deep_sleep(uint64_t wakeup_timeout_us, uint32_t current_wakeup_gpio_level)
{
    ESP_LOGI(TAG, "Preparation for deep sleep...");

    if (current_wakeup_gpio_level == 0)
    {
        main_current_wakeup_mode = ESP_EXT1_WAKEUP_ANY_HIGH;
    }
    else
    {
        main_current_wakeup_mode = ESP_EXT1_WAKEUP_ANY_LOW;
    }

    main_sleep_enter_time_us = esp_rtc_get_time_us();

    esp_sleep_enable_ext1_wakeup_io(BIT(PULSE_COUNTER_GPIO), main_current_wakeup_mode);
    esp_sleep_enable_timer_wakeup(wakeup_timeout_us);
    esp_deep_sleep_start();                                                     // (ai gen): Enter deep sleep mode
}

static void main_reset_to_factory_settings()
{
    ESP_LOGW(TAG, "Factory reset...");

    esp_zb_factory_reset();                                                     // send "Leave" package to network
    vTaskDelay(pdMS_TO_TICKS(1000));

    // nvs_flash_erase();
    // nvs_flash_init();
    main_settings.factory_reset_flag = true;
    main_save_settings(PARAM_FACTORY_RESET_FLAG);

    ESP_LOGI(TAG, "Complete. Chip reset after 2 seconds..");
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();                                                              // (ai gen): Restart the ESP32
}

static void main_load_settings(uint32_t param_mask)
{
    esp_err_t err;

    if (param_mask & PARAM_FACTORY_RESET_FLAG)
    {
        err = flash_load_param("reset_flag", FLASH_PARAM_TYPE_U8, &main_settings.factory_reset_flag);
    }

    if (param_mask & PARAM_WAKEUP_PERIOD_MIN)
    {
        err = flash_load_param("wakeup_min", FLASH_PARAM_TYPE_U32, &main_settings.wakeup_period_min);
    }

    ESP_LOGI(TAG, "Settings loaded. Err: %d, Reset_flag: %d",  (int)err, (int)main_settings.factory_reset_flag);
}

static void main_save_settings(uint32_t param_mask)
{
    esp_err_t err;

    if (param_mask & PARAM_FACTORY_RESET_FLAG)
    {
        err = flash_write_param("reset_flag", FLASH_PARAM_TYPE_U8, &main_settings.factory_reset_flag);
    }

    if (param_mask & PARAM_WAKEUP_PERIOD_MIN)
    {
        err = flash_write_param("wakeup_min", FLASH_PARAM_TYPE_U32, &main_settings.wakeup_period_min);
    }

    ESP_LOGI(TAG, "Settings saved! Err: %d, Reset_flag: %d", (int)err, (int)main_settings.factory_reset_flag);
}

static bool main_need_to_sleep_further()
{
    uint64_t wakeup_time_us = esp_rtc_get_time_us();
    main_planned_sleep_us -= (wakeup_time_us - main_sleep_enter_time_us);
    return (bool)(main_planned_sleep_us > (WAKEUP_THRESHOLD_SEC * TIME_US_IN_SEC));
}

//==============================================================================
