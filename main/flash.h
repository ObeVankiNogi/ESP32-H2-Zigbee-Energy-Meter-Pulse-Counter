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
#include "esp_err.h"

//==============================================================================

typedef enum
{
    FLASH_PARAM_TYPE_U8,
    FLASH_PARAM_TYPE_U16,
    FLASH_PARAM_TYPE_U32,
    FLASH_PARAM_TYPE_U64,

    FLASH_MAX_PARAM_TYPE
} flash_param_type_e;                                                            // (ai gen): Supported data types for NVS storage operations

//==============================================================================

esp_err_t flash_init();
void flash_deinit();
esp_err_t flash_load_param(const char *param_name, flash_param_type_e param_type, void *param_ptr);
esp_err_t flash_write_param(const char *param_name, flash_param_type_e param_type, void *param_ptr);

//==============================================================================
