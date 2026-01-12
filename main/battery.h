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

void battery_init();
void battery_deinit();
uint16_t battery_get_voltage_mv();
uint8_t battery_get_percentage();                                               // (ai gen): Returns battery level as a percentage (0-100)

//==============================================================================
