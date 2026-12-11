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
#include <string.h>

#include "rid_util.h"

#define SEEN_SLOTS 16

/* Store counter for each message type for each mac address. */
typedef struct {
    ble_addr_t addr;
    uint8_t counter[16];
} seen_addr_t;

static seen_addr_t seen[SEEN_SLOTS];
static size_t seen_next;

int rid_util_message_is_duplicate(
    const ble_addr_t *addr, const rid_message_t *message, uint8_t counter
) {
    seen_addr_t *slot = NULL;
    uint8_t type = rid_message_get_type(message);

    /* Check if we have already seen this mac address. */
    for (size_t i = 0; i < SEEN_SLOTS; i++) {
        if (ble_addr_cmp(&seen[i].addr, addr) == 0) {
            slot = &seen[i];
            break;
        }
    }

    /* New mac address, assign it a new slot. */
    if (slot == NULL) {
        slot = &seen[seen_next];
        seen_next = (seen_next + 1) % SEEN_SLOTS;
        slot->addr = *addr;
        memset(slot->counter, 0, sizeof(slot->counter));
    }

    /* If we have already seen this return 1. */
    if (slot->counter[type] == counter) {
        return 1;
    }

    /* If not, save the counter and return 0. */
    slot->counter[type] = counter;
    return 0;
}
