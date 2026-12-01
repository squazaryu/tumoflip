#pragma once

/* Private read-only Desktop cache; not a new application/SDK ABI. */
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t total_mib;
    uint32_t free_mib;
    uint32_t valid; /* 0/1; no implicit bytes in the cached representation. */
} StoragePanelSpace;

struct Storage;
void storage_panel_read(struct Storage* storage, StoragePanelSpace* space, bool request);
void storage_panel_tick(struct Storage* storage);
void storage_panel_invalidate(struct Storage* storage);
