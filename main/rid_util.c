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
