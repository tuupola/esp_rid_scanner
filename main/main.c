#include <esp_log.h>

#include "rid/version.h"

static const char *TAG = "main";

void app_main(void) {
    ESP_LOGI(TAG, "librid %s", rid_version_to_string());
}
