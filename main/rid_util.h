#ifndef RID_UTIL_H
#define RID_UTIL_H

#include <stdint.h>

#include <host/ble_hs.h>

#include "rid/message.h"

int rid_util_message_is_duplicate(
    const ble_addr_t *addr, const rid_message_t *message, uint8_t counter
);

#endif
