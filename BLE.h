#ifndef BLE_H
#define BLE_H

#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Include NimBLE headers
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

// Public Function Prototypes
void ble_config(void);
void ble_server_start(void);
void ble_send_data(uint32_t *data, uint32_t length);
void ble_app_task_start(uint32_t *data, uint32_t size_of_data,
                        uint32_t interval_ms);

// ********************** Macros *********************** //
#define DEVICE_NAME "MD_Nimble"

typedef struct {
  uint8_t Mode;
  uint8_t Speed;
  uint8_t Direction;
  uint8_t Status;
  // keep adding the rest of the elements: Motor Status Data, Battery Status
  // Data, GPS Data, IMU Data, etc.
} BLE_Data_Struct;

#endif /* BLE_H */
