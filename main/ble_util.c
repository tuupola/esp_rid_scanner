/*

MIT No Attribution

Copyright 2026 Mika Tuupola

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

-cut-

SPDX-License-Identifier: MIT-0

*/
#include <stdio.h>

#include <esp_log.h>
#include <host/ble_hs.h>
#include <nimble/nimble_port.h>
#include <nimble/nimble_port_freertos.h>
#include <nvs_flash.h>
#include <os/endian.h>

#include "sdkconfig.h"

#include "ble_util.h"
#include "rid/message.h"
#include "rid/transport.h"
#include "rid_util.h"

#define BT_MIN_DATA_LEN (RID_TRANSPORT_BT_MESSAGE_OFFSET + RID_MESSAGE_SIZE)

static const char *TAG = "ble_util";

/* NimBLE stores mac address reversed so cannot use MAC2STR. */
static const char *mac_to_string(const ble_addr_t *addr) {
    static char buf[18];

    snprintf(
        buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", addr->val[5], addr->val[4],
        addr->val[3], addr->val[2], addr->val[1], addr->val[0]
    );
    return buf;
}

#if defined(CONFIG_RID_OUTPUT_JSON)
static int print_json(
    const ble_addr_t *addr, int8_t rssi, uint8_t counter, const rid_message_t *message
) {
    int rc;
    static char json[2048];

    /* Convert the message to JSON. */
    rc = rid_message_to_json(message, json, sizeof(json), NULL);
    if (rc < 0) {
        ESP_LOGE(TAG, "JSON encode failed: %s", rid_error_to_string(rc));
        return rc;
    }

    /* Add mac, counter and rssi to the JSON and print. */
    printf(
        "{\"mac\": \"%s\", \"rssi\": %hhd, \"counter\": %hhu, %s\n", mac_to_string(addr),
        rssi, counter, json + 1
    );
    return 0;
}
#endif

#if defined(CONFIG_RID_OUTPUT_CSV)
static void print_csv(
    const ble_addr_t *addr, int8_t rssi, uint8_t counter, const rid_message_t *message
) {
    const uint8_t *bytes = (const uint8_t *)message;
    size_t size = rid_message_size(message);

    printf("%s,%hhd,%hhu,", mac_to_string(addr), rssi, counter);
    for (size_t i = 0; i < size; i++) {
        printf("%02X", bytes[i]);
    }
    printf("\n");
}
#endif

#if defined(CONFIG_RID_OUTPUT_SIMPLE_CSV)
static void print_simple_csv(
    const ble_addr_t *addr, int8_t rssi, uint8_t counter, const rid_message_t *message
) {
    rid_message_type_t type = rid_message_get_type(message);

    printf(
        "%lu,%s,%hhd,%hhu,%s\n", esp_log_timestamp(), mac_to_string(addr), rssi, counter,
        rid_message_type_to_string(type)
    );
}
#endif

static int scan_event(struct ble_gap_event *event, void *arg) {
    (void)arg;

    switch (event->type) {
        /* Extended advertising event. */
        case BLE_GAP_EVENT_EXT_DISC: {
            uint8_t *data, length, counter;
            const rid_message_t *message;
            const struct ble_gap_ext_disc_desc *disc = &event->ext_disc;

            /* Make sure we have complete data. */
            if (disc->data_status != BLE_GAP_EXT_ADV_DATA_STATUS_COMPLETE) {
                break;
            }

            /* Find service data with a 16-bit UUID. */
            data = ble_resolve_adv_data(
                disc->data, BLE_HS_ADV_TYPE_SVC_DATA_UUID16, disc->length_data, &length
            );

            /* Must be atleast 29 bytes. */
            if (data == NULL || length < BT_MIN_DATA_LEN) {
                break;
            }

            /* Check for 0xFFFA. */
            if (get_le16(data) != RID_TRANSPORT_BT_SERVICE_UUID) {
                break;
            }

            /* Check for 0x0D. */
            if (data[RID_TRANSPORT_BT_SERVICE_UUID_SIZE] != RID_TRANSPORT_BT_APP_CODE) {
                break;
            }

            message = (const rid_message_t *)(data + RID_TRANSPORT_BT_MESSAGE_OFFSET);
            counter = data[RID_TRANSPORT_BT_COUNTER_OFFSET];

            /* Filter duplicates based on mac addres and message counter. */
            /* Bluetooth duplicate filter works only with exteded advertising. */
            if (rid_util_message_is_duplicate(&disc->addr, message, counter)) {
                break;
            }

#if defined(CONFIG_RID_OUTPUT_JSON)
            print_json(&disc->addr, disc->rssi, counter, message);
#endif
#if defined(CONFIG_RID_OUTPUT_CSV)
            print_csv(&disc->addr, disc->rssi, counter, message);
#endif
#if defined(CONFIG_RID_OUTPUT_SIMPLE_CSV)
            print_simple_csv(&disc->addr, disc->rssi, counter, message);
#endif

            ESP_LOG_BUFFER_HEXDUMP(TAG, data, length, ESP_LOG_DEBUG);
            break;
        }
        /* Discovery complete, should not happen. */
        case BLE_GAP_EVENT_DISC_COMPLETE:
            ESP_LOGW(TAG, "BLE_GAP_EVENT_DISC_COMPLETE: %d", event->disc_complete.reason);
            break;
        default:
            ESP_LOGI(TAG, "Unknown event: %d", event->type);
            break;
    }

    return 0;
}

int ble_scan_start(void) {
    int rc;
    struct ble_gap_ext_disc_params uncoded = {0};
    struct ble_gap_ext_disc_params coded = {0};

    /* 100 ms interval, 30 ms window i.e. 30% for 1M. */
    uncoded.itvl = 0x00A0;
    uncoded.window = 0x0030;
    uncoded.passive = 1;

    /* 100 ms interval, 70 ms window i.e. 70% for coded PHY i.e. message packs. */
    coded.itvl = 0x00A0;
    coded.window = 0x0070;
    coded.passive = 1;

    /* Start passive scan on both 1M and Coded PHY. */
    rc = ble_gap_ext_disc(
        BLE_OWN_ADDR_PUBLIC, 0, 0, 0, BLE_HCI_SCAN_FILT_NO_WL, 0, &uncoded, &coded,
        //BLE_OWN_ADDR_PUBLIC, 0, 0, 0, BLE_HCI_SCAN_FILT_NO_WL, 0, &uncoded, &coded,
        //BLE_OWN_ADDR_PUBLIC, 127, 1, 2, BLE_HCI_SCAN_FILT_NO_WL, 0, &uncoded, &coded,
        scan_event, NULL
    );
    if (rc != 0) {
        ESP_LOGE(TAG, "Bluetooth LE scan start failed: %d", rc);
        return rc;
    }

    ESP_LOGI(TAG, "Bluetooth LE scan started.");
    return 0;
}

static void on_reset(int reason) {
    ESP_LOGE(TAG, "NimBLE reset: %d", reason);
}

static void on_sync(void) {
    ESP_LOGI(TAG, "NimBLE sync");
    (void)ble_scan_start();
}

static void host_task(void *param) {
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

int ble_util_init(void) {
    esp_err_t err;

    /* Boilerplate making sure NVS is usable. */
    err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "NVS erase failed: %s", esp_err_to_name(err));
            return err;
        }
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed: %s", esp_err_to_name(err));
        return err;
    }

    err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NimBLE init failed: %s", esp_err_to_name(err));
        return err;
    }

    /* NimBLE global */
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;
    nimble_port_freertos_init(host_task);
    return 0;
}
