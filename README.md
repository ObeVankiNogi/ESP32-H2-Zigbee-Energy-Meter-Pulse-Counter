# Zigbee Energy Meter Pulse Counter (ESP32-H2)

A low-power Zigbee end device designed to count LED pulses from energy meter  and report energy consumption to a Zigbee hub.

## Device Scheme

![System Diagram](docs/scheme.png)

## Device Algorithm

The device operates using an efficient duty-cycle algorithm to maximize battery life:

### 1. Pulse Detection (Deep Sleep)
* The device spends most of its time in **Deep Sleep** mode to conserve power.
* Pulse counting is handled by **EXT1 wakeup source**.
* Every time the energy meter generates a LED pulse, the MCU wakes up briefly just to increment the counter in **RTC RAM** and immediately returns to sleep.

### 2. Scheduled Data Reporting
* The device wakes up fully based on a configurable timer (`WAKEUP_PERIOD_MIN`).
* Upon timer wakeup, it performs the following steps:
    * **Battery Check:** Measures current battery voltage. (This feature currently disabled)
    * **Zigbee Stack Init:** Powers on the radio and connects to the existing Zigbee network.
    * **Data Sync:** Calculates the total kWh based on accumulated pulses and the `pulses-per-Wh` constant.
    * **Attribute Reporting:** Sends the updated values to the coordinator (Hub).
    * **Wait for Commands:** Stays active for a few seconds to receive any configuration changes (like new report intervals).

## Hardware & Power Consumption Notes

### Current Limitations
Currently, I am using a generic **LM393 comparator** module from AliExpress for pulse detection. Please note that this specific module has high quiescent current and is not optimized for low-power battery operation. A custom low-power comparator circuit is recommended for production.

### Development Board Optimization
For testing, I used the **ESP32-H2 Super Mini**. Out of the box, this board is not ideal for Deep Sleep due to several power-hungry components. According to research by Stefan Labich (see [this forum post](https://tomasmcguinness.com/2025/08/29/matter-low-power-on-an-esp32-h2/)), the main power drains are:
* The addressable RGB LED.
* The battery charging IC.
* The onboard LDO voltage regulator.

**Recommendation:** To achieve a Deep Sleep current of **~20µA** (excluding the photodiode circuit), it is better to use a bare **ESP32-H2-WROOM-3** module. Additionally, using a **LiFePO4 battery** (max 3.6V) connected directly to the 3.3V pin allows you to bypass the LDO and charger, eliminating their conversion losses.

![System Diagram](docs/scheme_2.png)

---

## Operating Modes

The device has two distinct modes: **Work Mode** and **Configuration Mode**.

### 1. Configuration Mode
* **How to enter:** Power on the device or press the **RESET** button (Cold boot).
* **Indication:** The blue LED will blink.
* **Function:** In this mode, the device stays awake for **10 minutes** to allow for Zigbee pairing and remote configuration (setting pulses-per-Wh, etc.).
* **Manual Sleep:** Short press the **BOOT** button to force the device into Work Mode immediately.
* **Factory Reset:** Press and hold the **BOOT** button for **3 seconds** while in Configuration Mode.

#### Configuration via Zigbee

You can adjust device parameters remotely without physical access:
* **Initial energy value in kWh**
* **Pulses per Wh**
* **Reporting Interval**

### 2. Work Mode
* After 10 minutes (or manual trigger), the device enters **Deep Sleep**.
* It only wakes up to count pulses or to send scheduled reports to the Zigbee coordinator.
* Settings **cannot** be changed in this mode to save power.

## Project Structure

* `main.c`: Power management, sleep logic, and system orchestration.
* `zigbee.c`: Zigbee stack initialization and cluster implementation.
* `pulse_counter.c`: Low-level GPIO interrupt handling for pulse detection.
* `energy_counter.c`: Logic for converting pulses to Wh/kWh.
* `settings.h`: Global configuration.

## Building

**ESP-IDF v6.0**


## License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.