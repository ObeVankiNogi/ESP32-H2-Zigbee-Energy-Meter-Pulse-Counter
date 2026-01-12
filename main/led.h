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

#include <stdint.h>

//==============================================================================

typedef enum
{
    LED_BLUE,
    LED_RGB_RED,
    LED_RGB_GREEN,
    LED_RGB_BLUE,

    LED_MAX
} led_e;

typedef enum
{
    LED_ON,
    LED_OFF,

    LED_MAX_STATE
} led_state_e;

//==============================================================================

void led_init();
void led_deinit();
void led_set_state(led_e led, led_state_e state);
void led_blink(led_e led, uint32_t period_ms, uint32_t pulse_width_ms);         // (ai gen): Asynchronous blinking using queues and tasks

//==============================================================================
