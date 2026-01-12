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

void pulse_counter_init(bool is_factory_reset);
uint32_t pulse_counter_deinit();
uint32_t pulse_counter_get();
void pulse_counter_increase();
void pulse_counter_decrease(uint32_t decrease_value);                            // (ai gen): Subtracts a specific value from the total count

//==============================================================================
