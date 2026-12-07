#include <esp_log.h>

#include "ble_util.h"
#include "rid/version.h"

static const char *TAG = "main";

void app_main(void) {
    int rc;

    ESP_LOGI(TAG, "librid %s", rid_version_to_string());

    rc = ble_util_init();
    if (rc != 0) {
        ESP_LOGE(TAG, "Bluetooth LE init failed: %d", rc);
    }
}
