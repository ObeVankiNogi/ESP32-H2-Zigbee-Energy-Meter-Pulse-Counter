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
    BUTTON_PRESSED,
    BUTTON_RELEASED,
    BUTTON_HOLD,                                                                 // (ai gen): Triggered periodically during long press
} button_state_e;

typedef void (*button_callback_t)(button_state_e state, uint32_t hold_sec);      // (ai gen): Callback for button events with duration

//==============================================================================

void button_init(button_callback_t callback);
void button_deinit();

//==============================================================================
