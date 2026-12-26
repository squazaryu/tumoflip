#include "plugin_manager_i.h"

#include <loader/firmware_api/firmware_api.h>
#include <storage/storage.h>
#include <toolbox/path.h>

#include <m-array.h>
#include <m-algo.h>

#include <furi.h>

#define TAG "Plugins"

ARRAY_DEF(FlipperApplicationList, FlipperApplication*, M_PTR_OPLIST) // NOLINT
#define M_OPL_FlipperApplicationList_t() ARRAY_OPLIST(FlipperApplicationList, M_PTR_OPLIST)

struct PluginManager {
    const char* application_id;
    uint32_t api_version;
    Storage* storage;
    FlipperApplicationList_t libs;
    const ElfApiInterface* api_interface;
};

PluginManager* plugin_manager_alloc(
    const char* application_id,
    uint32_t api_version,
    const ElfApiInterface* api_interface) {
    PluginManager* manager = malloc(sizeof(PluginManager));
    manager->application_id = application_id;
    manager->api_version = api_version;
    manager->api_interface = api_interface ? api_interface : firmware_api_interface;
    manager->storage = furi_record_open(RECORD_STORAGE);
    FlipperApplicationList_init(manager->libs);
    return manager;
}

void plugin_manager_free(PluginManager* manager) {
    furi_check(manager);

    for
        M_EACH(loaded_lib, manager->libs, FlipperApplicationList_t) {
            flipper_application_free(*loaded_lib);
        }
    FlipperApplicationList_clear(manager->libs);
    furi_record_close(RECORD_STORAGE);
    free(manager);
}

static PluginManagerLoadStatus
    plugin_manager_preload_status_to_load_status(FlipperApplicationPreloadStatus status) {
    switch(status) {
    case FlipperApplicationPreloadStatusSuccess:
        return PluginManagerLoadStatusSuccess;
    case FlipperApplicationPreloadStatusInvalidFile:
        return PluginManagerLoadStatusInvalidFile;
    case FlipperApplicationPreloadStatusNotEnoughMemory:
        return PluginManagerLoadStatusNotEnoughMemory;
    case FlipperApplicationPreloadStatusInvalidManifest:
        return PluginManagerLoadStatusInvalidManifest;
    case FlipperApplicationPreloadStatusApiTooOld:
        return PluginManagerLoadStatusApiTooOld;
    case FlipperApplicationPreloadStatusApiTooNew:
        return PluginManagerLoadStatusApiTooNew;
    case FlipperApplicationPreloadStatusTargetMismatch:
        return PluginManagerLoadStatusTargetMismatch;
    default:
        return PluginManagerLoadStatusLoadError;
    }
}

static PluginManagerLoadStatus plugin_manager_load_single_detailed_internal(
    PluginManager* manager,
    const char* path,
    bool scanning) {
    furi_check(manager);
    FlipperApplication* lib = flipper_application_alloc(manager->storage, manager->api_interface);

    PluginManagerLoadStatus status = PluginManagerLoadStatusSuccess;
    do {
        FlipperApplicationPreloadStatus preload_res = flipper_application_preload(lib, path);

        if(preload_res != FlipperApplicationPreloadStatusSuccess) {
            FURI_LOG_E(TAG, "Err: preload %s", path);
            status = plugin_manager_preload_status_to_load_status(preload_res);
            break;
        }

        if(!flipper_application_is_plugin(lib)) {
            FURI_LOG_E(TAG, "Not a plugin %s", path);
            status = PluginManagerLoadStatusNotPlugin;
            break;
        }

        FlipperApplicationLoadStatus load_status = flipper_application_map_to_memory(lib);
        if(load_status != FlipperApplicationLoadStatusSuccess) {
            FURI_LOG_E(TAG, "Err: load %s", path);
            status = load_status == FlipperApplicationLoadStatusMissingImports ?
                         PluginManagerLoadStatusMissingImports :
                         PluginManagerLoadStatusLoadError;
            break;
        }

        const FlipperAppPluginDescriptor* app_descriptor =
            flipper_application_plugin_get_descriptor(lib);

        if(!app_descriptor) {
            FURI_LOG_E(TAG, "No descriptor: %s", path);
            status = PluginManagerLoadStatusMissingDescriptor;
            break;
        }

        if(strcmp(app_descriptor->appid, manager->application_id) != 0) {
            if(scanning) {
                FURI_LOG_D(TAG, "Not ours, skipping %s", path);
            } else {
                FURI_LOG_E(TAG, "App id mismatch %s", path);
            }
            status = PluginManagerLoadStatusApplicationIdMismatch;
            break;
        }

        if(app_descriptor->ep_api_version != manager->api_version) {
            FURI_LOG_E(TAG, "API version mismatch %s", path);
            status = PluginManagerLoadStatusAPIVersionMismatch;
            break;
        }

        if(!app_descriptor->entry_point) {
            FURI_LOG_E(TAG, "Missing entry point %s", path);
            status = PluginManagerLoadStatusLoadError;
            break;
        }

        FlipperApplicationList_push_back(manager->libs, lib);
    } while(false);

    if(status != PluginManagerLoadStatusSuccess) {
        flipper_application_free(lib);
    }

    return status;
}

PluginManagerLoadStatus
    plugin_manager_load_single_detailed(PluginManager* manager, const char* path) {
    return plugin_manager_load_single_detailed_internal(manager, path, false);
}

static PluginManagerError
    plugin_manager_load_status_to_error(PluginManagerLoadStatus status) {
    if(status == PluginManagerLoadStatusSuccess) {
        return PluginManagerErrorNone;
    } else if(status == PluginManagerLoadStatusApplicationIdMismatch) {
        return PluginManagerErrorApplicationIdMismatch;
    } else if(status == PluginManagerLoadStatusAPIVersionMismatch) {
        return PluginManagerErrorAPIVersionMismatch;
    }

    return PluginManagerErrorLoaderError;
}

PluginManagerError plugin_manager_load_single(PluginManager* manager, const char* path) {
    return plugin_manager_load_status_to_error(
        plugin_manager_load_single_detailed_internal(manager, path, false));
}

static PluginManagerError
    plugin_manager_load_all_internal(PluginManager* manager, const char* path, const char* prefix) {
    furi_check(manager);
    File* directory = storage_file_alloc(manager->storage);
    char file_name_buffer[256];
    FuriString* file_name = furi_string_alloc();
    PluginManagerError result = PluginManagerErrorNone;
    do {
        if(!storage_dir_open(directory, path)) {
            FURI_LOG_E(TAG, "Err: open dir %s", path);
            result = PluginManagerErrorLoaderError;
            break;
        }
        while(storage_dir_read(directory, NULL, file_name_buffer, sizeof(file_name_buffer))) {
            furi_string_set(file_name, file_name_buffer);
            if(!furi_string_end_with_str(file_name, ".fal")) {
                continue;
            }
            if(prefix && !furi_string_start_with_str(file_name, prefix)) {
                continue;
            }

            path_concat(path, file_name_buffer, file_name);
            FURI_LOG_D(TAG, "Loading %s", furi_string_get_cstr(file_name));
            const PluginManagerLoadStatus status = plugin_manager_load_single_detailed_internal(
                manager, furi_string_get_cstr(file_name), true);
            if(status != PluginManagerLoadStatusSuccess &&
               status != PluginManagerLoadStatusApplicationIdMismatch &&
               result == PluginManagerErrorNone) {
                const PluginManagerError error = plugin_manager_load_status_to_error(status);
                FURI_LOG_E(TAG, "Err: load %s", furi_string_get_cstr(file_name));
                result = error;
            }
        }

        // storage_dir_read() uses FSE_NOT_EXIST for a normal end-of-directory;
        // any other error means that the scan may have been truncated.
        const FS_Error read_error = storage_file_get_error(directory);
        if(read_error != FSE_OK && read_error != FSE_NOT_EXIST) {
            FURI_LOG_E(
                TAG,
                "Err: read dir %s: %s",
                path,
                storage_file_get_error_desc(directory));
            if(result == PluginManagerErrorNone) result = PluginManagerErrorLoaderError;
        }
    } while(false);
    storage_dir_close(directory);
    storage_file_free(directory);
    furi_string_free(file_name);
    return result;
}

PluginManagerError plugin_manager_load_all(PluginManager* manager, const char* path) {
    return plugin_manager_load_all_internal(manager, path, NULL);
}

PluginManagerError plugin_manager_load_all_with_prefix(
    PluginManager* manager,
    const char* path,
    const char* prefix) {
    furi_check(prefix);
    return plugin_manager_load_all_internal(manager, path, prefix);
}

uint32_t plugin_manager_get_count(PluginManager* manager) {
    furi_check(manager);

    return FlipperApplicationList_size(manager->libs);
}

const FlipperAppPluginDescriptor* plugin_manager_get(PluginManager* manager, uint32_t index) {
    furi_check(manager);

    FlipperApplication* app = *FlipperApplicationList_get(manager->libs, index);
    return flipper_application_plugin_get_descriptor(app);
}

const void* plugin_manager_get_ep(PluginManager* manager, uint32_t index) {
    furi_check(manager);

    const FlipperAppPluginDescriptor* lib_descr = plugin_manager_get(manager, index);
    furi_check(lib_descr);
    return lib_descr->entry_point;
}
