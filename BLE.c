#include "BLE.h"

static const char *BLE_TAG = "Nimble";

//static uint32_t BLE_Frame_Transmit[20] = {0};

// Characteristic value handle
static uint16_t gatt_srv_chr_val_handle;

// Data buffer for outbound notifications
static uint32_t gatt_payload_buffer[500];

uint32_t Write_buf[128]; // Clienting writing to mbuf and then copying the data
                         // to Write_buf the characteristics

static uint32_t gatt_payload_length = 0;

static bool is_connected = false;

static uint16_t current_conn_handle = 0;
// Periodic task related variables
static uint32_t *app_task_payload = NULL;
static uint32_t app_task_payload_length = 0;
static uint32_t app_task_interval_ms = 0;

// Forward Declaration of Characterisitcs Access Call Back Function:
static int gatt_chr_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg);
// Forward declaration of host reset callback function
static void ble_reset(int reason);
static void ble_sync(void);
// UUID128 for GATT service (must be in little endian format):
// 70d146f7-815b-4768-a33a-c402551b66a6
static const ble_uuid128_t gatt_srv_svc_uuid =
    BLE_UUID128_INIT(0xa6, 0x66, 0x1b, 0x55, 0x02, 0xc4, 0x3a, 0xa3, 0x68, 0x47,
                     0x5b, 0x81, 0xf7, 0x46, 0xd1, 0x70);
// UUID128 for GATT service characterisitc (must be in little endian format):
// 820aebea-a01a-4cb0-a29d-8e756e9aeeac
static const ble_uuid128_t gatt_srv_chr_uuid =
    BLE_UUID128_INIT(0xac, 0xee, 0x9a, 0x6e, 0x75, 0x8e, 0x9d, 0xa2, 0xb0, 0x4c,
                     0x1a, 0xa0, 0xea, 0xeb, 0x0a, 0x82);
static const struct ble_gatt_chr_def ble_gatt_srv_chr[] = {
    {.uuid = &gatt_srv_chr_uuid.u,
     .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE |
              BLE_GATT_CHR_F_NOTIFY | BLE_GATT_CHR_F_INDICATE,
     .val_handle = &gatt_srv_chr_val_handle,
     .access_cb = gatt_chr_access_cb},
    {0}};

static const struct ble_gatt_svc_def ble_gatt_table[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &gatt_srv_svc_uuid.u,
     .characteristics = ble_gatt_srv_chr},
    {0}};
// Interface for changing some ble parameters as listed below:
// 1. Device Name
// 2. Transmit Min and Max Interval
// 3. Connection Latency
// 4. Maximum Transmit Unit (MTU)
// 5. Data Length Extension (DLE)
void ble_config() {}

static void ble_init() {
  int rc;
  ble_svc_gap_init();
  ble_svc_gatt_init();
  rc = ble_gatts_count_cfg(ble_gatt_table);
  if (rc != 0) {
    ESP_LOGE(BLE_TAG, "Failed to config the stack for defined services: %d",
             rc);
    return;
  }
  rc = ble_gatts_add_svcs(ble_gatt_table);
  if (rc != 0) {
    ESP_LOGE(BLE_TAG, "Failed to add the services to BLE: %d", rc);
    return;
  }
  ble_hs_cfg.reset_cb = ble_reset;
  ble_hs_cfg.sync_cb = ble_sync;
  // Set Local MTU to 500
  ble_att_set_preferred_mtu(500);
}

static void ble_host_task(void *param) {
  ESP_LOGI(BLE_TAG, "BLE Stack RTOS Task Started");
  nimble_port_run();
  nimble_port_freertos_deinit();
}

// Interface for starting the ble device
// 1. Init the flash
// 2. Init the Nimble port
// 3. ble_Init() : Init the Nimble stack (GAP, set security, GATT, services &
// Charecteristics, event group callback function)
// 4.  Nimble port run
void ble_server_start()

{
  esp_err_t rc;

  // 1. Init the flash for BLE stack
  rc = nvs_flash_init();
  if (rc == ESP_ERR_NVS_NO_FREE_PAGES || rc == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ESP_ERROR_CHECK(nvs_flash_init());
  }

  // 2. Init the Nimble port
  rc = nimble_port_init();
  if (rc != ESP_OK) {
    ESP_LOGE(BLE_TAG, "Failed to initilize the Nimble port %d", rc);
    return;
  }

  // 3. ble_Init() : Init the Nimble stack (GAP, set security, GATT, services &
  // Charecteristics, event group callback function)
  ble_init();
  // 4. Nimble port run

  nimble_port_freertos_init(ble_host_task);
}

// When write or read happens for the characterisitic of the service, this call
// back function is called. It provides data for the stack when the stack asks
// for it.
static int gatt_chr_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg) {
  if (attr_handle == gatt_srv_chr_val_handle) {
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
      // Stack is attempting to read the value (this happens during
      // notifications/indication)
      int rc =
          os_mbuf_append(ctxt->om, gatt_payload_buffer, gatt_payload_length);
      return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    } else if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
      ESP_LOGI(BLE_TAG, "Client wrote data to characteristic!");
      ble_hs_mbuf_to_flat(ctxt->om, Write_buf, sizeof(Write_buf), NULL);
      return 0;
    }
  }
  return BLE_ATT_ERR_UNLIKELY;
}

// GAP event call back function to handle different GAP events
static int ble_gap_event_cb(struct ble_gap_event *event, void *arg) {
  struct ble_gap_adv_params adv_params;

  switch (event->type) {
  case BLE_GAP_EVENT_CONNECT:
    ESP_LOGI(BLE_TAG, "Connection %s; status=%d",
             event->connect.status == 0 ? "established" : "failed",
             event->connect.status);
    if (event->connect.status == 0) {
      is_connected = true;
      current_conn_handle = event->connect.conn_handle;
    } else {
      // Resume setup if failed
      memset(&adv_params, 0, sizeof adv_params);
      adv_params.conn_mode = BLE_GAP_CONN_MODE_UND; // any device can connect
      adv_params.disc_mode =
          BLE_GAP_DISC_MODE_GEN; // discoverable by any device
      ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &adv_params,
                        ble_gap_event_cb, NULL);
    }
    break;

  case BLE_GAP_EVENT_DISCONNECT:
    ESP_LOGI(BLE_TAG, "Disconnect; reason=%d", event->disconnect.reason);
    is_connected = false;

    // Resume advertising
    memset(&adv_params, 0, sizeof adv_params);
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &adv_params,
                      ble_gap_event_cb, NULL);
    break;

  case BLE_GAP_EVENT_SUBSCRIBE:
    ESP_LOGI(BLE_TAG,
             "Subscribe event; conn_handle=%d attr_handle=%d reason=%d "
             "previ=%d curi=%d",
             event->subscribe.conn_handle, event->subscribe.attr_handle,
             event->subscribe.reason, event->subscribe.prev_indicate,
             event->subscribe.cur_indicate);
    break;

  case BLE_GAP_EVENT_MTU:
    ESP_LOGI(BLE_TAG, "MTU Update event; conn_handle=%d mtu=%d",
             event->mtu.conn_handle, event->mtu.value);
    break;
  }
  return 0;
}

static void ble_reset(int reason) {
  ESP_LOGE(BLE_TAG, "Reseting the BLE host. Reason: %d", reason);
  return;
}

static void ble_sync(void) {
  int rc;
  // set BLE device address
  ble_hs_util_ensure_addr(BLE_OWN_ADDR_RANDOM);
  // setup BLE device name
  ble_svc_gap_device_name_set(DEVICE_NAME);
  // setup advertising fields
  struct ble_hs_adv_fields adv_fields;
  memset(&adv_fields, 0, sizeof(adv_fields));
  adv_fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
  adv_fields.name = (uint8_t *)DEVICE_NAME;
  adv_fields.name_len = strlen(DEVICE_NAME);
  adv_fields.name_is_complete = 1;
  rc = ble_gap_adv_set_fields(&adv_fields);
  if (rc != 0) {
    ESP_LOGE(BLE_TAG, "Failed to set advertising fields. rc = %d", rc);
    return;
  }
  // setup GAP advertising parameters
  struct ble_gap_adv_params adv_params;
  memset(&adv_params, 0, sizeof(adv_params));
  adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
  adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
  ble_gap_adv_start(BLE_OWN_ADDR_RANDOM, NULL, BLE_HS_FOREVER, &adv_params,
                    ble_gap_event_cb, NULL);
}

void ble_send_data(uint32_t *data, uint32_t length) {
  if (is_connected && length <= sizeof(gatt_payload_buffer)) {
    // Copy the target payload to our buffer
    memcpy(gatt_payload_buffer, data, length);
    gatt_payload_length = length;

    // Notify the stack that the characteristic data was updated. This will
    // prompt NimBLE to fire a BLE_GATT_ACCESS_OP_READ_CHR event specifically
    // to scoop up the `gatt_payload_buffer` and notify connected subscribers.
    ble_gatts_chr_updated(gatt_srv_chr_val_handle);
  } else if (length > sizeof(gatt_payload_buffer)) {
    ESP_LOGW(BLE_TAG, "Payload too large for buffer.");
  }
}

static void ble_app_RTOStask_Func(void *pvParameters) {
  ESP_LOGI(BLE_TAG,
           "BLE App Periodic Task Started with interval %" PRIu32 " ms",
           app_task_interval_ms);
  while (1) {
    vTaskDelay(pdMS_TO_TICKS(app_task_interval_ms));
    if (app_task_payload != NULL) {
      ble_send_data(app_task_payload, app_task_payload_length);
    }
  }
}

void ble_app_task_start(uint32_t *data, uint32_t size, uint32_t interval_ms) {
  app_task_payload = data;
  app_task_payload_length = size;
  app_task_interval_ms = interval_ms;

  // Create the task. Adjust the RTOS task priority if needed.
  xTaskCreate((TaskFunction_t)ble_app_RTOStask_Func, "ble_app_task", 4096, NULL,
              5, NULL);
}
/*
static void BLE_Transmit_PackFrame(BLE_Data_Struct *Params) {
  // memset(Frame, 0, 8); // set all bits and bytes to zero before packing new
  // data to the frame
  *(gatt_payload_buffer) |=Params->Mode & 0x07; // Max value of Mode is 5 (int).
Needs maximum 3 bits of Frame
  *(gatt_payload_buffer) |= (Params->Direction & 0x01) << 3; // Direction is
either 0 or 1. Needs only 1 bit on Frame.
  *(gatt_payload_buffer) |= (((uint16_t)(Params->Speed) / 10) & 0x0F) << 4;
  // Original speed in Params is fixed-point integer with two
  // decimal points. For...
  //... DashVCU and display we only need 1 decimal point. The max
  // value is 1000 which ...
  // ... needs 10 bits.
  *(gatt_payload_buffer + 1) |= (((uint16_t)(Params->Speed) / 10) >> 4) &
                                0x3f; // remaining 6 bits of scaled speed
                                      // (fixed-point with one decimal place)
  *(gatt_payload_buffer + 1) |= ((Params->SOC) & 0x03)
      << 6; // SOC (percentage battery remaining) is a fixed-point uint16_t, one
            // decimal point, max value 1000.
            //... needs 10 bits. 2 bits goes to Frame[1]
            // remaining 2 bits of SOC
  *(gatt_payload_buffer + 2) |=
      (Params->SOC >> 2) & 0xff; // remaining 8 bits of SOC
  // *************** Add potential error/warning messages here, like battery or
  // motor critical temperature message ************ //
}
  */
