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

#include "zigbee.h"
#include "esp_err.h"
#include "esp_check.h"
#include "esp_log.h"
#include "string.h"
#include "esp_zigbee_core.h"
#include "ha/esp_zigbee_ha_standard.h"
#include "zcl/esp_zigbee_zcl_power_config.h"

#include "settings.h"
#include "led.h"
#include "button.h"
#include "pulse_counter.h"
#include "energy_counter.h"
#include "battery.h"
#include "main.h"

//==============================================================================

#define ENDPOINT_1                          (1)                                 // (ai gen): Defines the primary endpoint ID for the main metering functionality
#define ENDPOINT_2                          (2)                                 // (ai gen): Defines the secondary endpoint ID used for configuration parameters
#define ENDPOINT_3                          (3)                                 // (ai gen): Defines the tertiary endpoint ID for additional device settings like wakeup periods

#define METERING_UNIT_OF_MEASURE_KWH_ID     (0x00)                              // (ai gen): ID for unit of measure in kWh for metering cluster
#define METERING_DEVICE_TYPE_ELECTRIC       (0x00)                              // (ai gen): Specifies the device type as electric metering
#define METERING_DIVISOR                    (1000)                              // (ai gen): Divisor used to scale summation values in metering (e.g., for Wh to kWh conversion)

#define INSTALLCODE_POLICY_ENABLE           false                               // (ai gen): Flag to enable or disable install code policy in Zigbee configuration
#define DEFAULT_AGING_TIMEOUT               ESP_ZB_ED_AGING_TIMEOUT_128MIN      // (ai gen): Default timeout for end device aging in minutes
#define DEFAULT_KEEP_ALIVE                  300                                 // (ai gen): Default keep-alive interval in milliseconds for network maintenance

#define ESP_ZB_DEFAULT_RADIO_CONFIG()                       \
{                                                           \
    .radio_mode = ZB_RADIO_MODE_NATIVE,                     \
}

#define ESP_ZB_DEFAULT_HOST_CONFIG()                        \
{                                                           \
    .host_connection_mode = ZB_HOST_CONNECTION_MODE_NONE,   \
}

//==============================================================================

typedef enum
{
    ZIGBEE_SCHEDULER_NETWORK_INITIALIZATION = ESP_ZB_BDB_MODE_INITIALIZATION,   // (ai gen): Enum value for initializing the Zigbee network
    ZIGBEE_SCHEDULER_NETWORK_STEERING       = ESP_ZB_BDB_MODE_NETWORK_STEERING, // (ai gen): Enum value for steering the device into a network
    ZIGBEE_SCHEDULER_FORCE_METER_REPORT,                                        // (ai gen): Enum value to force a metering report to be sent
} zigbee_scheduler_param_e;

//==============================================================================

static const char *TAG = "ZIGBEE";                                              // (ai gen): Logging tag for Zigbee-related messages

static zigbee_callback_t zigbee_callback = NULL;                                // (ai gen): Pointer to user-provided callback function for Zigbee events
static bool zigbee_configutaion_mode = false;                                   // (ai gen): Boolean flag indicating if the device is in configuration mode

//==============================================================================

// (ai gen): Handler for Zigbee core actions like attribute changes
static esp_err_t zigbee_action_handler(esp_zb_core_action_callback_id_t callback_id, const void *message);

static void zigbee_task(void *pvParameters);                                    // (ai gen): Main task function that runs the Zigbee stack and handles operations
static esp_zb_ep_list_t* zigbee_create_endpoint();                              // (ai gen): Creates and returns the list of Zigbee endpoints for the device
static esp_zb_cluster_list_t* zigbee_create_ep1_clusters();                     // (ai gen): Creates clusters for endpoint 1 (main metering)
static esp_zb_cluster_list_t* zigbee_create_ep2_clusters();                     // (ai gen): Creates clusters for endpoint 2 (configuration)
static esp_zb_cluster_list_t* zigbee_create_ep3_clusters();                     // (ai gen): Creates clusters for endpoint 3 (additional settings)
static esp_zb_attribute_list_t* zigbee_create_basic_cluster();                  // (ai gen): Creates the basic cluster with device information attributes
static esp_zb_attribute_list_t* zigbee_create_identify_cluster();               // (ai gen): Creates the identify cluster for device identification
static esp_zb_attribute_list_t* zigbee_create_power_cluster();                  // (ai gen): Creates the power configuration cluster for battery info
static esp_zb_attribute_list_t* zigbee_create_metering_cluster();               // (ai gen): Creates the metering cluster for energy measurement
static esp_zb_attribute_list_t* zigbee_create_el_meas_cluster();                // (ai gen): Creates the electrical measurement cluster (currently unused)
static esp_zb_attribute_list_t* zigbee_create_a_out_cluster();                  // (ai gen): Creates analog output cluster for pulses per Wh
static esp_zb_attribute_list_t* zigbee_create_a_out_2_cluster();                // (ai gen): Creates analog output cluster for initial energy value
static esp_zb_attribute_list_t* zigbee_create_a_out_3_cluster();                // (ai gen): Creates analog output cluster for wakeup period

static void zigbee_scheduler_callback(uint8_t param);                           // (ai gen): Callback function for scheduled Zigbee actions like network joining or reporting
static void zigbee_force_attribute_report(uint8_t endpoint, uint16_t cluster_id, uint16_t attribute_id); // (ai gen): Forces a report of a specific attribute to the coordinator

static void zigbee_set_zcl_string(char *buffer, char *value);                  // (ai gen): Utility to set a ZCL string attribute (length + data)
static uint8_t zigbee_convert_battery_mv_to_zcl(uint16_t voltage_mv);          // (ai gen): Converts battery voltage from mV to ZCL format (decivolts)

//==============================================================================

void zigbee_init(zigbee_callback_t callback, bool is_configutaion_mode)
{
    zigbee_callback = callback;
    zigbee_configutaion_mode = is_configutaion_mode;

    esp_zb_platform_config_t config =
    {
        .radio_config = ESP_ZB_DEFAULT_RADIO_CONFIG(),
        .host_config = ESP_ZB_DEFAULT_HOST_CONFIG(),
    };

    ESP_ERROR_CHECK(esp_zb_platform_config(&config));
    xTaskCreate(zigbee_task, "zigbee_task", 16384, NULL, 3, NULL);
}

void zigbee_deinit()
{
    esp_zb_sleep_now();
}

void esp_zb_app_signal_handler(esp_zb_app_signal_t *signal_struct)
{
    uint32_t *p_sg_p       = signal_struct->p_app_signal;
    esp_err_t err_status   = signal_struct->esp_err_status;
    esp_zb_app_signal_type_t sig_type = *p_sg_p;

    switch (sig_type)
    {
        case ESP_ZB_ZDO_SIGNAL_SKIP_STARTUP:                                    // (ai gen): Starts commissioning in initialization mode to attempt reconnecting to previous network
        {
            ESP_LOGI(TAG, "Initialize Zigbee stack");
            esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_INITIALIZATION);
            break;
        }
        case ESP_ZB_BDB_SIGNAL_DEVICE_FIRST_START:
        case ESP_ZB_BDB_SIGNAL_DEVICE_REBOOT:
        {
            ESP_LOGI(TAG, "ESP_ZB_BDB_SIGNAL_DEVICE_REBOOT or FIRST_START");

            if (err_status == ESP_OK)
            {
                // ESP_LOGI(TAG, "Deferred driver initialization %s", deferred_driver_init() ? "failed" : "successful");
                ESP_LOGI(TAG, "Device started up in %s factory-reset mode", esp_zb_bdb_is_factory_new() ? "" : "non");

                if (esp_zb_bdb_is_factory_new())                                // (ai gen): If factory new, starts network steering to join a new network
                {
                    ESP_LOGI(TAG, "Start network steering");
                    esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_NETWORK_STEERING);
                }
                else                                                            // (ai gen): Schedules a forced meter report after 100ms
                {
                    ESP_LOGI(TAG, "Connected to zigbee network");
                    esp_zb_scheduler_alarm(zigbee_scheduler_callback, ZIGBEE_SCHEDULER_FORCE_METER_REPORT, 100);
                }
            }
            else
            {
                static uint32_t connect_attempt_counter = 0;

                if ((zigbee_configutaion_mode == true) || (connect_attempt_counter++ < RECONNECT_ATTEMPTS))
                {
                    // (ai gen): Schedules network steering after 1 second if reconnection attempts remain
                    esp_zb_scheduler_alarm(zigbee_scheduler_callback, ZIGBEE_SCHEDULER_NETWORK_STEERING, 1000);
                }
                else
                {
                    if (zigbee_callback != NULL)
                    {
                        zigbee_callback(ZIGBEE_NO_CONNECTION);                  // (ai gen): Calls callback to indicate no connection after max attempts
                    }
                }

                ESP_LOGW(TAG, "Failed to initialize Zigbee stack (status: %s)", esp_err_to_name(err_status));
            }
            break;
        }
        case ESP_ZB_BDB_SIGNAL_STEERING:
        {
            ESP_LOGI(TAG, "ESP_ZB_BDB_SIGNAL_STEERING");

            if (err_status == ESP_OK)                                           // successfully connected to Zigbee network
            {
                ESP_LOGI(TAG, "Successfully joined the network");
            }
            else
            {
                ESP_LOGI(TAG, "Steering failed (Status: %d). Trying again...", err_status);

                if (zigbee_configutaion_mode == true)
                {
                    // (ai gen): Retries steering in config mode
                    esp_zb_scheduler_alarm(zigbee_scheduler_callback, ZIGBEE_SCHEDULER_NETWORK_STEERING, 1000);
                }
            }
            break;
        }
        case ESP_ZB_ZDO_SIGNAL_LEAVE:                                           // device left network (was deleted by parent)
        {
            ESP_LOGI(TAG, "ESP_ZB_ZDO_SIGNAL_LEAVE");
            ESP_LOGW(TAG, "Device left the network! Initiating reset...");
            esp_zb_nvram_erase_at_start(true);                                  // (ai gen): Erases NVRAM to reset network settings on leave
            break;
        }
        case ESP_ZB_COMMON_SIGNAL_CAN_SLEEP:                                    //
        {
            ESP_LOGI(TAG, "ESP_ZB_COMMON_SIGNAL_CAN_SLEEP");
            // esp_zb_sleep_now();
            break;
        }
        case ESP_ZB_ZDO_SIGNAL_DEVICE_UPDATE:                                   // some changes on Zigbee-stack
        {
            ESP_LOGI(TAG, "ESP_ZB_ZDO_SIGNAL_DEVICE_UPDATE");
            break;
        }
        default:
            ESP_LOGI(TAG, "ZDO signal: %s (0x%x)", esp_zb_zdo_signal_to_string(sig_type), sig_type);
            break;
    }
}

// (ai gen): Processes callbacks for attribute sets and default responses
static esp_err_t zigbee_action_handler(esp_zb_core_action_callback_id_t callback_id, const void *message)
{
    esp_err_t ret = ESP_OK;

    ESP_LOGI(TAG, "Receive Zigbee action(0x%x) callback", callback_id);

    switch (callback_id)
    {
        case ESP_ZB_CORE_SET_ATTR_VALUE_CB_ID:
        {
            if (zigbee_configutaion_mode == false)
            {
                break;
            }

            esp_zb_zcl_set_attr_value_message_t *set_attr_msg = (esp_zb_zcl_set_attr_value_message_t *)message;

            if (
                set_attr_msg->info.cluster == ESP_ZB_ZCL_CLUSTER_ID_IDENTIFY
                &&
                set_attr_msg->attribute.id == ESP_ZB_ZCL_ATTR_IDENTIFY_IDENTIFY_TIME_ID
            ) {
                uint16_t identify_time = *(uint16_t *)set_attr_msg->attribute.data.value;

                ESP_LOGI(TAG, "Identify Time updated: %u seconds", identify_time);

                if (identify_time > 0)
                {
                    led_set_state(LED_BLUE, LED_ON);                            // (ai gen): Turns on blue LED during identify period
                }
                else
                {
                    led_set_state(LED_BLUE, LED_OFF);                           // (ai gen): Turns off blue LED when identify time ends
                }
            }
            else if (
                set_attr_msg->info.cluster == ESP_ZB_ZCL_CLUSTER_ID_ANALOG_OUTPUT
                &&
                set_attr_msg->attribute.id == ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_PRESENT_VALUE_ID
            ) {
                float new_value = *(float *)set_attr_msg->attribute.data.value;

                if (set_attr_msg->info.dst_endpoint == 1)
                {
                    energy_counter_set_pulses_per_wh((uint32_t)new_value);      // (ai gen): Updates pulses per Wh in energy counter
                    ESP_LOGI(TAG, "Pulses per Wh updated: %d", (uint32_t)new_value);
                }
                else if (set_attr_msg->info.dst_endpoint == 2)
                {
                    uint64_t new_value_wh = (uint64_t)(new_value * METERING_DIVISOR);

                    energy_counter_set_total_energy((uint32_t)new_value_wh);    // (ai gen): Sets total energy in Wh

                    esp_zb_zcl_set_attribute_val(                               // (ai gen): Updates summation attribute in metering cluster
                        ENDPOINT_1,
                        ESP_ZB_ZCL_CLUSTER_ID_METERING,
                        ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
                        ESP_ZB_ZCL_ATTR_METERING_CURRENT_SUMMATION_DELIVERED_ID,
                        &new_value_wh,
                        false);

                    // (ai gen): Schedules forced report after update
                    esp_zb_scheduler_alarm(zigbee_scheduler_callback, ZIGBEE_SCHEDULER_FORCE_METER_REPORT, 1000);

                    ESP_LOGI(TAG, "Init Energy Wh updated: %d", (uint32_t)new_value_wh);
                }
                else if (set_attr_msg->info.dst_endpoint == 3)
                {
                    main_set_wakeup_period((uint32_t)new_value);                // (ai gen): Updates the device's wakeup period
                    ESP_LOGI(TAG, "Wakeup period updated: %d", (uint32_t)new_value);
                }
            }
            break;
        }
        case ESP_ZB_CORE_CMD_DEFAULT_RESP_CB_ID:
        {
            esp_zb_zcl_cmd_default_resp_message_t *resp_message = (esp_zb_zcl_cmd_default_resp_message_t *)message;

            ESP_LOGI(TAG, "Resp to cmd: %d. Status: %d, cluster: 0x%x, profile: %d",
                (int)resp_message->resp_to_cmd,
                (int)resp_message->status_code,
                (int)resp_message->info.cluster,
                (int)resp_message->info.profile);

            if (resp_message->info.cluster == ESP_ZB_ZCL_CLUSTER_ID_METERING)
            {
                if (resp_message->status_code == ESP_ZB_ZCL_STATUS_SUCCESS)
                {
                    if (zigbee_callback != NULL)
                    {
                        zigbee_callback(ZIGBEE_DATA_TRANSFERED);                // (ai gen): Invokes callback on successful metering data transfer
                    }
                }
            }
            break;
        }
        default:
            break;
    }

    return ret;
}

// (ai gen): Main Zigbee task: initializes config, endpoints, registers handlers, starts stack
static void zigbee_task(void *pvParameters)
{
    esp_zb_cfg_t zb_nwk_cfg =                                                   // (ai gen): Configuration for Zigbee end device role
    {
        .esp_zb_role = ESP_ZB_DEVICE_TYPE_ED,
        .install_code_policy = INSTALLCODE_POLICY_ENABLE,
        .nwk_cfg.zed_cfg =
        {
            .ed_timeout = DEFAULT_AGING_TIMEOUT,
            .keep_alive = DEFAULT_KEEP_ALIVE,
        },
    };

    esp_zb_init(&zb_nwk_cfg);

    esp_zb_ep_list_t *ep_list = zigbee_create_endpoint();                       // create endpoint, clusters, attributes
    esp_zb_device_register(ep_list);                                            // register device
    esp_zb_core_action_handler_register(zigbee_action_handler);
    esp_zb_set_primary_network_channel_set(ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK);
    ESP_ERROR_CHECK(esp_zb_start(false));                                       // (ai gen): Starts Zigbee without resetting persistent data
    esp_zb_set_node_descriptor_power_source(false);
    esp_zb_stack_main_loop();                                                   // (ai gen): Enters the main loop of the Zigbee stack
}

// (ai gen): Creates and configures the endpoint list with three endpoints
static esp_zb_ep_list_t* zigbee_create_endpoint(void)
{
    esp_zb_ep_list_t *ep_list = esp_zb_ep_list_create();

    esp_zb_endpoint_config_t ep1_config =
    {
        .endpoint = ENDPOINT_1,                                                 // endpoint number
        .app_device_id = ESP_ZB_HA_METER_INTERFACE_DEVICE_ID,                   // device type: Metering
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,                              // profile: Home Automation
    };

    esp_zb_cluster_list_t *ep1_cluster_list = zigbee_create_ep1_clusters();
    esp_zb_ep_list_add_ep(ep_list, ep1_cluster_list, ep1_config);

    esp_zb_endpoint_config_t ep2_config =
    {
        .endpoint = ENDPOINT_2,                                                 // endpoint number
        .app_device_id = ESP_ZB_HA_METER_INTERFACE_DEVICE_ID,                   // device type: Metering
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,                              // profile: Home Automation
    };

    esp_zb_cluster_list_t *ep2_cluster_list = zigbee_create_ep2_clusters();
    esp_zb_ep_list_add_ep(ep_list, ep2_cluster_list, ep2_config);

        esp_zb_endpoint_config_t ep3_config =
    {
        .endpoint = ENDPOINT_3,                                                 // endpoint number
        .app_device_id = ESP_ZB_HA_METER_INTERFACE_DEVICE_ID,                   // device type: Metering
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,                              // profile: Home Automation
    };

    esp_zb_cluster_list_t *ep3_cluster_list = zigbee_create_ep3_clusters();
    esp_zb_ep_list_add_ep(ep_list, ep3_cluster_list, ep3_config);

    return ep_list;
}

// (ai gen): Sets up clusters for endpoint 1 including basic, identify, power, metering, and analog output
static esp_zb_cluster_list_t* zigbee_create_ep1_clusters()
{
    esp_zb_cluster_list_t *cluster_list = esp_zb_zcl_cluster_list_create();

    esp_zb_cluster_list_add_basic_cluster(cluster_list, zigbee_create_basic_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_identify_cluster(cluster_list, zigbee_create_identify_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_power_config_cluster(cluster_list, zigbee_create_power_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_metering_cluster(cluster_list, zigbee_create_metering_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_analog_output_cluster(cluster_list, zigbee_create_a_out_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);

    return cluster_list;
}

// (ai gen): Sets up clusters for endpoint 2: basic, identify, analog output for initial energy
static esp_zb_cluster_list_t* zigbee_create_ep2_clusters()
{
    esp_zb_cluster_list_t *cluster_list = esp_zb_zcl_cluster_list_create();

    esp_zb_cluster_list_add_basic_cluster(cluster_list, esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_BASIC), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_identify_cluster(cluster_list, zigbee_create_identify_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_analog_output_cluster(cluster_list, zigbee_create_a_out_2_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    // esp_zb_cluster_list_add_electrical_meas_cluster(cluster_list, zigbee_create_el_meas_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);

    return cluster_list;
}

// (ai gen): Sets up clusters for endpoint 3: basic, identify, analog output for wakeup period
static esp_zb_cluster_list_t* zigbee_create_ep3_clusters()
{
    esp_zb_cluster_list_t *cluster_list = esp_zb_zcl_cluster_list_create();

    esp_zb_cluster_list_add_basic_cluster(cluster_list, esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_BASIC), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_identify_cluster(cluster_list, zigbee_create_identify_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    esp_zb_cluster_list_add_analog_output_cluster(cluster_list, zigbee_create_a_out_3_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);
    // esp_zb_cluster_list_add_electrical_meas_cluster(cluster_list, zigbee_create_el_meas_cluster(), ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);

    return cluster_list;
}

// (ai gen): Configures basic cluster attributes like manufacturer, model, firmware, and power source
static esp_zb_attribute_list_t* zigbee_create_basic_cluster()
{
    char manufacturer[16], model[16], fw_version[16];
    uint8_t power_source = 0x03;                                                // Battery

    esp_zb_attribute_list_t *basic_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_BASIC);

    zigbee_set_zcl_string(manufacturer, MANUFACTURER_NAME);
    zigbee_set_zcl_string(model, MODEL_NAME);
    zigbee_set_zcl_string(fw_version, FIRMWARE_VERSION);

    esp_zb_basic_cluster_add_attr(basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, manufacturer);
    esp_zb_basic_cluster_add_attr(basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, model);
    esp_zb_basic_cluster_add_attr(basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_SW_BUILD_ID, fw_version);
    esp_zb_basic_cluster_add_attr(basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_POWER_SOURCE_ID, &power_source);

    return basic_cluster;
}

// (ai gen): Configures identify cluster with identify time attribute
static esp_zb_attribute_list_t* zigbee_create_identify_cluster()
{
    uint16_t identify_time = 0;

    esp_zb_attribute_list_t *identify_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_IDENTIFY);
    esp_zb_identify_cluster_add_attr(identify_cluster, ESP_ZB_ZCL_ATTR_IDENTIFY_IDENTIFY_TIME_ID, &identify_time);
    return identify_cluster;
}

// (ai gen): Configures power config cluster with battery voltage and percentage remaining
static esp_zb_attribute_list_t* zigbee_create_power_cluster()
{
    uint8_t batt_voltage = 30; // read_battery_voltage_mv();
    uint8_t batt_remaining = 200;

    esp_zb_attribute_list_t *power_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_POWER_CONFIG);
    esp_zb_power_config_cluster_add_attr(power_cluster, ESP_ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_VOLTAGE_ID, &batt_voltage);
    esp_zb_power_config_cluster_add_attr(power_cluster, ESP_ZB_ZCL_ATTR_POWER_CONFIG_BATTERY_PERCENTAGE_REMAINING_ID, &batt_remaining);
    return power_cluster;
}

// (ai gen): Configures metering cluster attributes including summation, unit, multiplier, divisor, and device type
static esp_zb_attribute_list_t* zigbee_create_metering_cluster()
{
    uint64_t summation = energy_counter_get_total_energy_wh();
    uint8_t measure_unit = METERING_UNIT_OF_MEASURE_KWH_ID;                     // kWh
    uint8_t device_type = METERING_DEVICE_TYPE_ELECTRIC;                        // electricity
    uint32_t multiplier = 1;                                                    // multiplier 1
    uint32_t divisor = METERING_DIVISOR;                                        // divisor 1000

    esp_zb_attribute_list_t *metering_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_METERING);

    esp_zb_cluster_add_attr(metering_cluster, ESP_ZB_ZCL_CLUSTER_ID_METERING,
        ESP_ZB_ZCL_ATTR_METERING_CURRENT_SUMMATION_DELIVERED_ID,
        ESP_ZB_ZCL_ATTR_TYPE_U48, ESP_ZB_ZCL_ATTR_ACCESS_READ_ONLY | ESP_ZB_ZCL_ATTR_ACCESS_REPORTING, &summation);

    esp_zb_cluster_add_attr(metering_cluster, ESP_ZB_ZCL_CLUSTER_ID_METERING,
        ESP_ZB_ZCL_ATTR_METERING_UNIT_OF_MEASURE_ID,
        ESP_ZB_ZCL_ATTR_TYPE_8BIT_ENUM, ESP_ZB_ZCL_ATTR_ACCESS_READ_ONLY, &measure_unit);

    esp_zb_cluster_add_attr(metering_cluster, ESP_ZB_ZCL_CLUSTER_ID_METERING,
        ESP_ZB_ZCL_ATTR_METERING_MULTIPLIER_ID,
        ESP_ZB_ZCL_ATTR_TYPE_U24, ESP_ZB_ZCL_ATTR_ACCESS_READ_ONLY, &multiplier);

    esp_zb_cluster_add_attr(metering_cluster, ESP_ZB_ZCL_CLUSTER_ID_METERING,
        ESP_ZB_ZCL_ATTR_METERING_DIVISOR_ID,
        ESP_ZB_ZCL_ATTR_TYPE_U24, ESP_ZB_ZCL_ATTR_ACCESS_READ_ONLY, &divisor);

    esp_zb_cluster_add_attr(metering_cluster, ESP_ZB_ZCL_CLUSTER_ID_METERING,
        ESP_ZB_ZCL_ATTR_METERING_METERING_DEVICE_TYPE_ID,
        ESP_ZB_ZCL_ATTR_TYPE_8BITMAP, ESP_ZB_ZCL_ATTR_ACCESS_READ_ONLY, &device_type);

    // static uint8_t summation_formatting = 0x81;
    // esp_zb_cluster_add_attr(metering_cluster, ESP_ZB_ZCL_CLUSTER_ID_METERING,
    //     ESP_ZB_ZCL_ATTR_METERING_SUMMATION_FORMATTING_ID,
    //     ESP_ZB_ZCL_ATTR_TYPE_8BITMAP, ESP_ZB_ZCL_ATTR_ACCESS_READ_ONLY, &summation_formatting);

    return metering_cluster;
}

// (ai gen): Configures electrical measurement cluster with active power attribute (commented out usage)
static esp_zb_attribute_list_t* zigbee_create_el_meas_cluster()
{
    int16_t active_power = 0;

    // active_power = energy_counter_get_current_power();

    esp_zb_attribute_list_t *electrical_meas_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_ELECTRICAL_MEASUREMENT);
    esp_zb_electrical_meas_cluster_add_attr(electrical_meas_cluster, ESP_ZB_ZCL_ATTR_ELECTRICAL_MEASUREMENT_ACTIVE_POWER_ID, &active_power);
    return electrical_meas_cluster;
}

// (ai gen): Configures analog output for pulses per Wh with min/max values and description
static esp_zb_attribute_list_t* zigbee_create_a_out_cluster()
{
   float pulses_per_wh_f = (float)energy_counter_get_pulses_per_wh();
   float min_value = 1;
   float max_value = 10000;
   char desc_pulses[] = {14, 'P', 'u', 'l', 's', 'e', 's', ' ', 'p', 'e', 'r', ' ', 'W', 'h', ' '};

    esp_zb_attribute_list_t *a_out_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_ANALOG_OUTPUT);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_PRESENT_VALUE_ID, &pulses_per_wh_f);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_MIN_PRESENT_VALUE_ID, &min_value);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_MAX_PRESENT_VALUE_ID, &max_value);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_DESCRIPTION_ID, desc_pulses);
    return a_out_cluster;
}

// (ai gen): Configures analog output for initial energy in kWh with min/max and description
static esp_zb_attribute_list_t* zigbee_create_a_out_2_cluster()
{
    float initial_energy_f = 0.0;
    float min_value = 0.0;
    float max_value = 16777216.0;
    char desc_energy[] = {15, 'I', 'n', 'i', 't', ' ', 'E', 'n', 'e', 'r', 'g', 'y', ' ', 'k', 'W', 'h'};

    esp_zb_attribute_list_t *a_out_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_ANALOG_OUTPUT);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_PRESENT_VALUE_ID, &initial_energy_f);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_MIN_PRESENT_VALUE_ID, &min_value);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_MAX_PRESENT_VALUE_ID, &max_value);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_DESCRIPTION_ID, desc_energy);
    return a_out_cluster;
}

// (ai gen): Configures analog output for wakeup period in minutes with min/max and description
static esp_zb_attribute_list_t* zigbee_create_a_out_3_cluster()
{
    float wakeup_period_min = (float)main_get_wakeup_period();
    float min_value = 1.0;
    float max_value = 1440.0;
    char desc_energy[] = {17, 'W', 'a', 'k', 'e', 'u', 'p', ' ', 'p', 'e', 'r', 'i', 'o', 'd', ' ', 'm', 'i', 'n'};

    esp_zb_attribute_list_t *a_out_cluster = esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_ANALOG_OUTPUT);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_PRESENT_VALUE_ID, &wakeup_period_min);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_MIN_PRESENT_VALUE_ID, &min_value);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_MAX_PRESENT_VALUE_ID, &max_value);
    esp_zb_analog_output_cluster_add_attr(a_out_cluster, ESP_ZB_ZCL_ATTR_ANALOG_OUTPUT_DESCRIPTION_ID, desc_energy);
    return a_out_cluster;
}

// (ai gen): Handles scheduled tasks based on parameter, like commissioning or forcing reports
static void zigbee_scheduler_callback(uint8_t param)
{
    zigbee_scheduler_param_e scheduler_param = (zigbee_scheduler_param_e)param;

    switch (scheduler_param)
    {
        case ZIGBEE_SCHEDULER_NETWORK_INITIALIZATION:
        case ZIGBEE_SCHEDULER_NETWORK_STEERING:
        {
            // (ai gen): Starts commissioning and logs error if failed
            ESP_RETURN_ON_FALSE(esp_zb_bdb_start_top_level_commissioning(scheduler_param) == ESP_OK, , TAG, "Failed to start Zigbee commissioning");
            break;
        }
        case ZIGBEE_SCHEDULER_FORCE_METER_REPORT:
        {
            // (ai gen): Forces report of current summation attribute
            zigbee_force_attribute_report(ENDPOINT_1, ESP_ZB_ZCL_CLUSTER_ID_METERING, ESP_ZB_ZCL_ATTR_METERING_CURRENT_SUMMATION_DELIVERED_ID);
            break;
        }
        default:
            break;
    }
}

// (ai gen): Constructs and sends a forced attribute report command to the coordinator
static void zigbee_force_attribute_report(uint8_t endpoint_id, uint16_t cluster_id, uint16_t attribute_id)
{
    esp_zb_zcl_report_attr_cmd_t report_cmd;
    esp_err_t err;

    // basic coomand information
    report_cmd.zcl_basic_cmd.src_endpoint = endpoint_id;
    report_cmd.zcl_basic_cmd.dst_endpoint = 1;                                  // coordinator endpoint number
    report_cmd.address_mode = ESP_ZB_APS_ADDR_MODE_16_ENDP_PRESENT;

    // recipient's address (coordinator usually 0x0000)
    report_cmd.zcl_basic_cmd.dst_addr_u.addr_short = 0x0000;                    // or use esp_zb_get_parent_short_addr() if needed

    // cluster and attribute
    report_cmd.clusterID = cluster_id;
    report_cmd.attributeID = attribute_id;

    // Дополнительные флаги
    report_cmd.direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_CLI;                     // from server to client (for reporting)
    report_cmd.manuf_specific = false;                                          //
    report_cmd.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;          //
    report_cmd.dis_default_resp = false;                                        // disable default responce

    if ((err = esp_zb_zcl_report_attr_cmd_req(&report_cmd)) == ESP_OK)
    {
        ESP_LOGI("ZIGBEE", "Metering report sent successfully");                // (ai gen): Logs success of report sending
    }
    else
    {
        ESP_LOGE("ZIGBEE", "Failed to send metering report: %s", esp_err_to_name(err)); // (ai gen): Logs error if report sending fails
    }
}

static void zigbee_set_zcl_string(char *buffer, char *value)
{
    buffer[0] = (char) strlen(value);                                           // (ai gen): Sets ZCL string format: first byte length, then string data
    memcpy(buffer + 1, value, buffer[0]);
}

static uint8_t zigbee_convert_battery_mv_to_zcl(uint16_t voltage_mv)
{
    return (uint8_t)(voltage_mv / 100);                                         // (ai gen): Converts millivolts to ZCL battery voltage unit (100mV increments)
}

//==============================================================================
