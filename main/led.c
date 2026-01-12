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

#include "led.h"
#include "driver/gpio.h"
#include "led_strip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "settings.h"

//==============================================================================

#define LED_BLUE_GPIO           (13)
#define LED_RGB_GPIO            (8)

#define LED_RGB_BRIGHT          (20)                                             // (ai gen): Global brightness value for RGB channels

//==============================================================================

typedef struct
{
    uint32_t period_ms;
    uint32_t pulse_width_ms;
} led_queue_msg_t;

typedef void (*led_event_handler_t)();

//==============================================================================

static const char *TAG = "LED";

static SemaphoreHandle_t led_mutex = NULL;                                       // (ai gen): Protects shared LED hardware resources
static led_strip_handle_t led_strip;
static QueueHandle_t led_task_queue[LED_MAX];
static led_event_handler_t led_event_handler[LED_MAX][LED_MAX_STATE] = { NULL };
static uint32_t led_rgb_store_bright[3] = { 0, 0, 0 };                           // (ai gen): Stores current R, G, B intensity levels

//==============================================================================

static void led_blue_init();
static void led_blue_on();
static void led_blue_off();

static void led_rgb_init();
static void led_rgb_set_color(uint32_t red, uint32_t green, uint32_t blue);
static void led_rgb_red_on();
static void led_rgb_green_on();
static void led_rgb_blue_on();
static void led_rgb_red_off();
static void led_rgb_green_off();
static void led_rgb_blue_off();

static void led_blink_handler(led_e led);
static void led_blue_task(void *pvParameter);
static void led_rgb_red_task(void *pvParameter);
static void led_rgb_green_task(void *pvParameter);
static void led_rgb_blue_task(void *pvParameter);

//==============================================================================

void led_init()
{
#if USE_LED
    led_mutex = xSemaphoreCreateMutex();

    led_blue_init();
    led_rgb_init();

    led_event_handler[LED_BLUE][LED_ON] = led_blue_on;
    led_event_handler[LED_BLUE][LED_OFF] = led_blue_off;

    led_event_handler[LED_RGB_RED][LED_ON] = led_rgb_red_on;
    led_event_handler[LED_RGB_GREEN][LED_ON] = led_rgb_green_on;
    led_event_handler[LED_RGB_BLUE][LED_ON] = led_rgb_blue_on;
    led_event_handler[LED_RGB_RED][LED_OFF] = led_rgb_red_off;
    led_event_handler[LED_RGB_GREEN][LED_OFF] = led_rgb_green_off;
    led_event_handler[LED_RGB_BLUE][LED_OFF] = led_rgb_blue_off;

    for (uint32_t i = 0; i < LED_MAX; i++)
    {
        led_task_queue[i] = xQueueCreate(2, sizeof(led_queue_msg_t));            // (ai gen): Shallow queue to prevent command backlog
    }

    xTaskCreate(led_blue_task, "led_blue_task", 2048, NULL, 10, NULL);
    xTaskCreate(led_rgb_red_task, "led_rgb_red_task", 2048, NULL, 10, NULL);
    xTaskCreate(led_rgb_green_task, "led_rgb_green_task", 2048, NULL, 10, NULL);
    xTaskCreate(led_rgb_blue_task, "led_rgb_blue_task", 2048, NULL, 10, NULL);
#endif // #if USE_LED
}

void led_deinit()
{
#if USE_LED
    led_blue_off();
    led_rgb_set_color(0, 0, 0);

    gpio_reset_pin(LED_BLUE_GPIO);
    gpio_reset_pin(LED_RGB_GPIO);
#endif // #if USE_LED
}

void led_set_state(led_e led, led_state_e state)
{
#if USE_LED
    assert(led < LED_MAX);
    assert(state < LED_MAX_STATE);

    if (led_event_handler[led][state] != NULL)
    {
        led_blink(led, 0, 0);                                                    // (ai gen): Reset blink state when setting static state
        led_event_handler[led][state]();
    }
#endif // #if USE_LED
}

void led_blink(led_e led, uint32_t period_ms, uint32_t pulse_width_ms)
{
#if USE_LED
    led_queue_msg_t queue_msg =
    {
        .period_ms = period_ms,
        .pulse_width_ms = pulse_width_ms,
    };

    xQueueSend(led_task_queue[led], &queue_msg, 0);                              // (ai gen): Pass blink parameters to the specific LED task
#endif // #if USE_LED
}

static void led_blue_init()
{
    gpio_reset_pin(LED_BLUE_GPIO);
    gpio_set_direction(LED_BLUE_GPIO, GPIO_MODE_OUTPUT);
}

static void led_blue_on()
{
    if (xSemaphoreTake(led_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        gpio_set_level(LED_BLUE_GPIO, 1);
    }

    xSemaphoreGive(led_mutex);
}

static void led_blue_off()
{
    if (xSemaphoreTake(led_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        gpio_set_level(LED_BLUE_GPIO, 0);
    }

    xSemaphoreGive(led_mutex);
}

static void led_rgb_init()
{
    static led_strip_config_t strip_config =
    {
        .strip_gpio_num = LED_RGB_GPIO,
        .max_leds = 1,
        .led_model = LED_MODEL_WS2812,
    };

    static led_strip_rmt_config_t rmt_config =
    {
        .resolution_hz = 10 * 1000 * 1000,                                      // 10MHz
    };

    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));
    led_rgb_set_color(0 ,0, 0);
}

static void led_rgb_set_color(uint32_t red, uint32_t green, uint32_t blue)
{
    if (xSemaphoreTake(led_mutex, pdMS_TO_TICKS(100)) == pdTRUE)
    {
        led_strip_set_pixel(led_strip, 0, red, green, blue);
        led_strip_refresh(led_strip);
    }

    xSemaphoreGive(led_mutex);
}

static void led_rgb_red_on()
{
    led_rgb_store_bright[0] = LED_RGB_BRIGHT;
    led_rgb_set_color(led_rgb_store_bright[0], led_rgb_store_bright[1], led_rgb_store_bright[2]);
}

static void led_rgb_green_on()
{
    led_rgb_store_bright[1] = LED_RGB_BRIGHT;
    led_rgb_set_color(led_rgb_store_bright[0], led_rgb_store_bright[1], led_rgb_store_bright[2]);
}

static void led_rgb_blue_on()
{
    led_rgb_store_bright[2] = LED_RGB_BRIGHT;
    led_rgb_set_color(led_rgb_store_bright[0], led_rgb_store_bright[1], led_rgb_store_bright[2]);
}

static void led_rgb_red_off()
{
    led_rgb_store_bright[0] = 0;
    led_rgb_set_color(led_rgb_store_bright[0], led_rgb_store_bright[1], led_rgb_store_bright[2]);
}

static void led_rgb_green_off()
{
    led_rgb_store_bright[1] = 0;
    led_rgb_set_color(led_rgb_store_bright[0], led_rgb_store_bright[1], led_rgb_store_bright[2]);
}

static void led_rgb_blue_off()
{
    led_rgb_store_bright[2] = 0;
    led_rgb_set_color(led_rgb_store_bright[0], led_rgb_store_bright[1], led_rgb_store_bright[2]);
}

static void led_blink_handler(led_e led)
{
    led_queue_msg_t queue_msg;
    uint32_t period_ms = portMAX_DELAY;
    uint32_t pulse_width_ms = portMAX_DELAY;

    while (1)
    {
        if (xQueueReceive(led_task_queue[led], &queue_msg, period_ms) == pdPASS)  // (ai gen): Wait for new blink timing or period timeout
        {
            if (queue_msg.period_ms != 0)
            {
                period_ms = pdMS_TO_TICKS(queue_msg.period_ms);
                pulse_width_ms = pdMS_TO_TICKS(queue_msg.pulse_width_ms);
            }
            else
            {
                period_ms = portMAX_DELAY;
                pulse_width_ms = portMAX_DELAY;
                continue;
            }
        }

        if (led == LED_BLUE) led_blue_on();
        else if (led == LED_RGB_RED) led_rgb_red_on();
        else if (led == LED_RGB_GREEN) led_rgb_green_on();
        else if (led == LED_RGB_BLUE) led_rgb_blue_on();

        if (xQueueReceive(led_task_queue[led], &queue_msg, pulse_width_ms) == pdPASS) // (ai gen): Handle pulse width duration
        {
            if (queue_msg.pulse_width_ms != 0)
            {
                period_ms = pdMS_TO_TICKS(queue_msg.period_ms);
                pulse_width_ms = pdMS_TO_TICKS(queue_msg.pulse_width_ms);
            }
            else
            {
                period_ms = portMAX_DELAY;
                pulse_width_ms = portMAX_DELAY;
            }
        }

        if (led == LED_BLUE) led_blue_off();
        else if (led == LED_RGB_RED) led_rgb_red_off();
        else if (led == LED_RGB_GREEN) led_rgb_green_off();
        else if (led == LED_RGB_BLUE) led_rgb_blue_off();
    }
}

static void led_blue_task(void *pvParameter)
{
    led_blink_handler(LED_BLUE);
}

static void led_rgb_red_task(void *pvParameter)
{
    led_blink_handler(LED_RGB_RED);
}

static void led_rgb_green_task(void *pvParameter)
{
    led_blink_handler(LED_RGB_GREEN);
}

static void led_rgb_blue_task(void *pvParameter)
{
    led_blink_handler(LED_RGB_BLUE);
}

//==============================================================================
