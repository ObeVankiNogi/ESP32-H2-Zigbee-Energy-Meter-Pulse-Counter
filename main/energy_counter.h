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

void energy_counter_init(bool is_factory_reset);
void energy_counter_denit();

uint64_t energy_counter_get_total_energy_wh();
void energy_counter_set_total_energy(uint32_t value);                            // (ai gen): Manual override for total energy value

uint32_t energy_counter_get_pulses_per_wh();
void energy_counter_set_pulses_per_wh(uint32_t value);                           // (ai gen): Configures the meter's pulse constant (imp/Wh)

//==============================================================================
