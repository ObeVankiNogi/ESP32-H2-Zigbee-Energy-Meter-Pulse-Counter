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

#include "pulse_counter.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "led.h"
#include "settings.h"

//==============================================================================

static const char *TAG = "PULSE COUNTER";                                       // (ai gen): Logging tag for pulse counter module

static RTC_DATA_ATTR uint32_t pulse_counter_total;                              // (ai gen): RTC-preserved total pulse count across deep sleeps
static QueueHandle_t pulse_counter_task_queue;                                  // (ai gen): Queue for handling GPIO events from ISR
static SemaphoreHandle_t pulse_counter_mutex = NULL;                            // (ai gen): Mutex for thread-safe access to pulse counter

//==============================================================================

static void pulse_counter_isr_handler(void* arg);                               // (ai gen): ISR handler for GPIO interrupts
static void pulse_counter_task(void *pvParameter);                              // (ai gen): Task to process queued GPIO events

//==============================================================================

void pulse_counter_init(bool is_factory_reset)
{
    if (is_factory_reset == true)
    {
        pulse_counter_total = 0;
    }

    pulse_counter_task_queue = xQueueCreate(10, sizeof(uint32_t));
    pulse_counter_mutex = xSemaphoreCreateMutex();

    gpio_config_t io_conf =
    {
        .intr_type      = GPIO_INTR_POSEDGE,                                    // (ai gen): Interrupt on positive (rising) edge
        .mode           = GPIO_MODE_INPUT,
        .pin_bit_mask   = (1ULL << PULSE_COUNTER_GPIO),
        .pull_down_en   = GPIO_PULLDOWN_ENABLE,
        .pull_up_en     = GPIO_PULLUP_DISABLE,
    };

    gpio_config(&io_conf);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(PULSE_COUNTER_GPIO, pulse_counter_isr_handler, (void*)PULSE_COUNTER_GPIO);
    xTaskCreate(pulse_counter_task, "pulse_counter_task", 2048, NULL, 2, NULL); // (ai gen): Create task with stack size 2048 and priority 2

    ESP_LOGI(TAG, "IRQ on rising edge on GPIO %d activated.", PULSE_COUNTER_GPIO);
}

uint32_t pulse_counter_deinit()
{
    uint32_t current_gpio_level;                                                // (ai gen): Disables interrupt, configures pull-up/down based on current level, returns GPIO level

    gpio_config_t io_conf =
    {
        .intr_type      = GPIO_INTR_DISABLE,
        .mode           = GPIO_MODE_INPUT,
        .pin_bit_mask   = (1ULL << PULSE_COUNTER_GPIO),
        .pull_down_en   = GPIO_PULLDOWN_DISABLE,
        .pull_up_en     = GPIO_PULLUP_DISABLE,
    };

    gpio_config(&io_conf);

    if ((current_gpio_level = (uint32_t)gpio_get_level(PULSE_COUNTER_GPIO)) == 0)
    {
        io_conf.pull_down_en = GPIO_PULLDOWN_ENABLE;                            // (ai gen): Enable pull-down if current level is low
    }
    else
    {
        io_conf.pull_up_en = GPIO_PULLUP_ENABLE;                                // (ai gen): Enable pull-up if current level is high
    }

    gpio_config(&io_conf);

    return current_gpio_level;
}

uint32_t pulse_counter_get()
{
    uint32_t return_value;
    xSemaphoreTake(pulse_counter_mutex, portMAX_DELAY);
    return_value = pulse_counter_total;
    xSemaphoreGive(pulse_counter_mutex);
    return return_value;                                                        // (ai gen): Returns current pulse count (thread-safe)
}

void pulse_counter_increase()
{
    if (pulse_counter_mutex != NULL) xSemaphoreTake(pulse_counter_mutex, portMAX_DELAY);
    pulse_counter_total++;                                                      // (ai gen): Increments pulse count (thread-safe)
    if (pulse_counter_mutex != NULL) xSemaphoreGive(pulse_counter_mutex);
}

// (ai gen): Decrements pulse count by given value (thread-safe)
void pulse_counter_decrease(uint32_t decrease_value)
{
    xSemaphoreTake(pulse_counter_mutex, portMAX_DELAY);
    pulse_counter_total -= decrease_value;
    xSemaphoreGive(pulse_counter_mutex);
}

static void IRAM_ATTR pulse_counter_isr_handler(void* arg)
{
    uint32_t gpio_num = (uint32_t)arg;                                          // (ai gen): ISR: queues GPIO number for task processing
    xQueueSendFromISR(pulse_counter_task_queue, &gpio_num, NULL);               // (ai gen): Send to queue from ISR context
}

static void pulse_counter_task(void *pvParameter)
{
    uint32_t gpio_num;                                                          // (ai gen): Processes queue: increments count, toggles LED, logs every 10 pulses

    while (1)
    {
        if(xQueueReceive(pulse_counter_task_queue, &gpio_num, portMAX_DELAY))
        {
            led_set_state(LED_RGB_RED, LED_ON);                                 // (ai gen): Turn on red LED for visual feedback
            pulse_counter_increase();

            if (pulse_counter_total % 10 == 0)
            {
                ESP_LOGI(TAG, "New impulse on GPIO %d. Total counter: %lu", gpio_num, pulse_counter_total);
            }

            led_set_state(LED_RGB_RED, LED_OFF);                                // (ai gen): Turn off red LED after processing
        }
    }
}

//========================================3======================================
