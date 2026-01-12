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
    ZIGBEE_NO_CONNECTION,                                                        // (ai gen): State when device is not joined to any network
    ZIGBEE_DATA_TRANSFERED,                                                      // (ai gen): State after successful attribute reporting
} zigbee_state_e;

typedef void (*zigbee_callback_t)(zigbee_state_e state);

//==============================================================================

void zigbee_init(zigbee_callback_t callback, bool configutaion_mode);            // (ai gen): Initialize stack with callback and config mode flag
void zigbee_deinit();

//==============================================================================
