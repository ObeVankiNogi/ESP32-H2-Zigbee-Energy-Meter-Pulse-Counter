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

#include "flash.h"
#include "esp_check.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"

//==============================================================================

#define NVS_NAMESPACE "storage"                                                  // (ai gen): Logical grouping for application parameters in NVS

//==============================================================================

static const char *TAG = "FLASH";

//==============================================================================

esp_err_t flash_init()
{
    esp_err_t ret = nvs_flash_init();

    if (ret != ESP_OK)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());                                      // (ai gen): Wipe flash if partition is corrupted or needs reformat
        nvs_flash_init();

        ESP_LOGI(TAG, "NVS init error: %d", ret);
    }

    return ret;
}

void flash_deinit()
{

}

esp_err_t flash_load_param(const char *param_name, flash_param_type_e param_type, void *param_ptr)
{
    assert(param_type < FLASH_MAX_PARAM_TYPE);

    nvs_handle_t my_handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &my_handle);            // (ai gen): Open in read-only mode to prevent accidental changes

    if (err == ESP_OK)
    {
        switch (param_type)
        {
            case FLASH_PARAM_TYPE_U8:
            {
                err = nvs_get_u8(my_handle, param_name, (uint8_t*)param_ptr);
                break;
            }
            case FLASH_PARAM_TYPE_U16:
            {
                err = nvs_get_u16(my_handle, param_name, (uint16_t*)param_ptr);
                break;
            }
            case FLASH_PARAM_TYPE_U32:
            {
                err = nvs_get_u32(my_handle, param_name, (uint32_t*)param_ptr);
                break;
            }
            case FLASH_PARAM_TYPE_U64:
            {
                err = nvs_get_u64(my_handle, param_name, (uint64_t*)param_ptr);
                break;
            }
            default:
                break;
        }

        nvs_close(my_handle);
    }

    return err;
}

esp_err_t flash_write_param(const char *param_name, flash_param_type_e param_type, void *param_ptr)
{
    assert(param_type < FLASH_MAX_PARAM_TYPE);

    nvs_handle_t my_handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &my_handle);

    if (err == ESP_OK)
    {
        switch (param_type)
        {
            case FLASH_PARAM_TYPE_U8:
            {
                err = nvs_set_u8(my_handle, param_name, *((uint8_t*)param_ptr));
                break;
            }
            case FLASH_PARAM_TYPE_U16:
            {
                err = nvs_set_u16(my_handle, param_name, *((uint16_t*)param_ptr));
                break;
            }
            case FLASH_PARAM_TYPE_U32:
            {
                err = nvs_set_u32(my_handle, param_name, *((uint32_t*)param_ptr));
                break;
            }
            case FLASH_PARAM_TYPE_U64:
            {
                err = nvs_set_u64(my_handle, param_name, *((uint64_t*)param_ptr));
                break;
            }
            default:
                break;
        }

        nvs_commit(my_handle);                                                   // (ai gen): Explicitly write pending changes from RAM to Flash
        nvs_close(my_handle);
    }

    return err;
}

//==============================================================================
