#include "storage_i.h"
#include "storage_panel_i.h"

void storage_panel_read(Storage* storage, StoragePanelSpace* space, bool request) {
    FURI_CRITICAL_ENTER();
    *space = storage->panel_space;
    if(request) storage->panel_space_requested = true;
    FURI_CRITICAL_EXIT();
}

void storage_panel_invalidate(Storage* storage) {
    FURI_CRITICAL_ENTER();
    storage->panel_space.valid = false;
    FURI_CRITICAL_EXIT();
}

void storage_panel_tick(Storage* storage) {
    bool requested;
    {
        FURI_CRITICAL_ENTER();
        requested = storage->panel_space_requested;
        storage->panel_space_requested = false;
        FURI_CRITICAL_EXIT();
    }
    if(!requested) return;

    /* Only Storage's existing idle tick executes this metadata query. */
    StorageData* data = &storage->storage[ST_EXT];
    StoragePanelSpace space = {0};
    uint64_t total = 0, available = 0;
    if(data->status == StorageStatusOK &&
       data->fs_api->common.fs_info(data, "/", &total, &available) == FSE_OK &&
       total >= (1U << 20) && available <= total && (total >> 20) <= UINT32_MAX) {
        space.total_mib = total >> 20;
        space.free_mib = available >> 20;
        space.valid = true;
    }
    {
        FURI_CRITICAL_ENTER();
        storage->panel_space = space;
        FURI_CRITICAL_EXIT();
    }
}
