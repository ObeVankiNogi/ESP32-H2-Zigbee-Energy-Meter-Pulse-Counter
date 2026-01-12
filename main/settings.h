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

// sleep, wakeup, work mode settings
#define WAKEUP_PERIOD_MIN                   (1)                                 // how often wakeup to send data
#define FORCE_SHUTDOWN_TIMEOUT_SEC          (60)                                //
#define ALLOW_SETTING_CHANGE_TIMEOUT_SEC    (600)                               //
#define WAKEUP_THRESHOLD_SEC                (10)                                // if we have less than 10 seconds before wake up don't go to deep sleep again
#define ACTIVE_IMPULSE_FRONT                (ESP_EXT1_WAKEUP_ANY_HIGH)          // front of impulse to count energy

// zigbee settings
#define MANUFACTURER_NAME                   "Energy"
#define MODEL_NAME                          "Pulse Counter"
#define FIRMWARE_VERSION                    "ver-1.0"
#define RECONNECT_ATTEMPTS                  (3)                                 // how many times zigbee will try to connect to network after wakeup

// pulse counter settings
#define PULSE_COUNTER_GPIO                  (10)                                // it should be RTC GPIO to be able to work in deep sleep mode

// energy counter settings
#define DEFAULT_PULSES_PER_WH               (100)                               // default value of pulses per Wh (this value should be on energy meter)

// led settings
#define USE_LED                             (1)                                 // we can enable\disable leds usage in code

//==============================================================================
