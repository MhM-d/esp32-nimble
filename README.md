# ESP32 NimBLE Standalone Server

A lightweight, high-performance Bluetooth Low Energy (BLE) server implementation for ESP32 using the NimBLE stack. This project provides a simple API to initialize a BLE server and transmit telemetry data periodically, designed specifically to work with the [BLE Windows Desktop App](https://github.com/MhM-d/ble-windows-app).
The BLE code and the BLE windows app have been developed to be a general code that can be used for a variaty of different applications and streaming data types. 
## 🚀 Key Features
- **NimBLE Stack**: Uses the memory-efficient NimBLE host for lower RAM consumption compared to Bluedroid.
- **Easy Initialization**: Start the server with a single function call.
- **Background Data Task**: Built-in FreeRTOS task handles periodic data transmission.
- **Customizable**: Easy to modify UUIDs and device names.

## 📱 Device Information
- **Default Device Name**: `MD_Nimble`

## 🛠️ Getting Started

### Prerequisites
- **ESP-IDF**: version 5.0 or later recommended.
- **NimBLE Component**: Ensure the NimBLE component is enabled in your project's `sdkconfig` (usually enabled by default in newer ESP-IDF versions).

### Installation
1. Copy `BLE.c` and `BLE.h` into your ESP-IDF project (e.g., in the `main` directory or a custom component).
2. Include `BLE.h` in your `main.c`.

## 📖 How to Use

### 1. Initialize the BLE Server
In your application's entry point (`app_main`), call the initialization function:

```c
#include "BLE.h"

void app_main(void) {
    // Initialize and start the BLE stack
    ble_server_start();
    
    // ... rest of your code
}
```

### 2. Start Data Transmission
To send data through the BLE server, use the `ble_app_task_start` function. This function creates a FreeRTOS task that periodically transmits your data array.

```c
uint32_t telemetry_data[10];

void app_main(void) {
    ble_server_start();

    // Start sending data every 100ms
    // Parameters: Data Pointer, Size of Data (total bytes), Interval (ms)
    ble_app_task_start(telemetry_data, sizeof(telemetry_data), 100);
}
```

## ⚠️ Important: Data Packing Rules

To ensure the **[BLE Windows Desktop App](https://github.com/MhM-d/ble-windows-app)** reads and presents the data correctly, you **must** follow these packing rules:

> [!IMPORTANT]
> **Use 4-Byte Allocation (uint32_t)**
> Each data point must be allocated to its own 4-byte slot. **Do NOT use bit-packing** (e.g., trying to squeeze multiple flags into a single byte). 
> 
> If data is packed tightly or using smaller types without padding, the desktop app will misinterpret the byte offsets, and your data will appear "mixed" or corrupted in the GUI.

**Example of Correct Packing:**
```c
uint32_t my_data[3];
my_data[0] = sensor_value_1; // 4 bytes
my_data[1] = sensor_value_2; // 4 bytes
my_data[2] = status_flags;   // 4 bytes
```

## 🔗 Related Projects
- **Desktop Companion**: [BLE Windows Desktop App](https://github.com/MhM-d/ble-windows-app) - Use this app to monitor and visualize the data sent from your ESP32.

## 📄 API Reference

### `void ble_server_start(void)`
Initializes the NVS flash, initializes the NimBLE port, configures the GAP/GATT services, and starts the BLE host task.

### `void ble_app_task_start(uint32_t *data, uint32_t size_of_data, uint32_t interval_ms)`
Starts a background FreeRTOS task that periodically sends the provided data buffer via BLE notifications.
- `data`: Pointer to the `uint32_t` array containing telemetry.
- `size_of_data`: Total size of the data buffer in bytes.
- `interval_ms`: Transmission frequency in milliseconds.

---

*Developed for high-performance ESP32 BLE applications.*
