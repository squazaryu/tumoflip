
#include <stdint.h>
#include <stddef.h>
#include <flipper_format/flipper_format.h>
#include <furi.h>
#include <core/dangerous_defines.h>
#include <core/memmgr_heap_i.h>
#include <storage/storage.h>
#include <gui/icon_i.h>

#include "animation_manager.h"
#include "animation_storage.h"
#include "desktop_profile.h"
#include <assets_dolphin_internal.h>
#include <assets_dolphin_blocking.h>

#define ANIMATION_META_FILE     "meta.txt"
#define ANIMATION_FRAMES_FILE   "frames.bin"
#define ANIMATION_DIR           EXT_PATH("dolphin")
#define ANIMATION_MANIFEST_FILE ANIMATION_DIR "/manifest.txt"
#define TAG "AnimStore"

#define ANIMATION_FRAME_BUNDLE_VERSION 1U

typedef struct {
    uint8_t magic[4];
    uint32_t payload_size;
    uint8_t version;
    uint8_t frame_count;
    uint8_t width;
    uint8_t height;
} AnimationFrameBundleHeader;

typedef struct {
    const uint8_t* bundled_data;
    const uint8_t* frames[];
} AnimationFrameStorage;

_Static_assert(sizeof(AnimationFrameBundleHeader) == 12U, "Unexpected frame bundle header size");

static const uint8_t animation_frame_bundle_magic[4] = {'T', 'F', 'A', 'B'};

static void animation_storage_free_bubbles(BubbleAnimation* animation);
static void animation_storage_free_frames(BubbleAnimation* animation);
static void animation_storage_free_animation(BubbleAnimation** storage_animation);
static BubbleAnimation* animation_storage_load_animation(const char* name);
static bool animation_storage_reload_frames(const char* name, BubbleAnimation* animation);

static bool animation_storage_load_single_manifest_info_from(
    StorageAnimationManifestInfo* manifest_info,
    const char* name,
    const char* manifest_path) {
    furi_assert(manifest_info);

    bool result = false;
    manifest_info->name = NULL;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    flipper_format_set_strict_mode(file, true);
    FuriString* read_string;
    read_string = furi_string_alloc();

    do {
        uint32_t u32value;
        if(FSE_OK != storage_sd_status(storage)) break;
        if(!flipper_format_file_open_existing(file, manifest_path)) break;

        if(!flipper_format_read_header(file, read_string, &u32value)) break;
        if(furi_string_cmp_str(read_string, "Flipper Animation Manifest")) break;

        /* skip other animation names */
        flipper_format_set_strict_mode(file, false);
        while(flipper_format_read_string(file, "Name", read_string) &&
              furi_string_cmp_str(read_string, name))
            ;
        if(furi_string_cmp_str(read_string, name)) break;
        flipper_format_set_strict_mode(file, true);

        manifest_info->name = strdup(furi_string_get_cstr(read_string));

        if(!flipper_format_read_uint32(file, "Min butthurt", &u32value, 1)) break;
        manifest_info->min_butthurt = u32value;
        if(!flipper_format_read_uint32(file, "Max butthurt", &u32value, 1)) break;
        manifest_info->max_butthurt = u32value;
        if(!flipper_format_read_uint32(file, "Min level", &u32value, 1)) break;
        manifest_info->min_level = u32value;
        if(!flipper_format_read_uint32(file, "Max level", &u32value, 1)) break;
        manifest_info->max_level = u32value;
        if(!flipper_format_read_uint32(file, "Weight", &u32value, 1)) break;
        manifest_info->weight = u32value;
        result = true;
    } while(0);

    if(!result && manifest_info->name) {
        free((void*)manifest_info->name);
        manifest_info->name = NULL;
    }
    furi_string_free(read_string);
    flipper_format_free(file);

    furi_record_close(RECORD_STORAGE);

    return result;
}

static bool
    animation_storage_list_contains(StorageAnimationList_t* animation_list, const char* name) {
    for
        M_EACH(item, *animation_list, StorageAnimationList_t) {
            if(strcmp(animation_storage_get_meta(*item)->name, name) == 0) return true;
        }
    return false;
}

static void animation_storage_append_manifest(
    StorageAnimationList_t* animation_list,
    const char* manifest_path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    /* Forbid skipping fields */
    flipper_format_set_strict_mode(file, true);
    FuriString* read_string;
    read_string = furi_string_alloc();

    do {
        uint32_t u32value;
        StorageAnimation* storage_animation = NULL;

        if(FSE_OK != storage_sd_status(storage)) break;
        if(!flipper_format_file_open_existing(file, manifest_path)) break;
        if(!flipper_format_read_header(file, read_string, &u32value)) break;
        if(furi_string_cmp_str(read_string, "Flipper Animation Manifest")) break;
        do {
            storage_animation = malloc(sizeof(StorageAnimation));
            storage_animation->external = true;
            storage_animation->animation = NULL;
            storage_animation->manifest_info.name = NULL;

            if(!flipper_format_read_string(file, "Name", read_string)) break;
            storage_animation->manifest_info.name = strdup(furi_string_get_cstr(read_string));

            if(!flipper_format_read_uint32(file, "Min butthurt", &u32value, 1)) break;
            storage_animation->manifest_info.min_butthurt = u32value;
            if(!flipper_format_read_uint32(file, "Max butthurt", &u32value, 1)) break;
            storage_animation->manifest_info.max_butthurt = u32value;
            if(!flipper_format_read_uint32(file, "Min level", &u32value, 1)) break;
            storage_animation->manifest_info.min_level = u32value;
            if(!flipper_format_read_uint32(file, "Max level", &u32value, 1)) break;
            storage_animation->manifest_info.max_level = u32value;
            if(!flipper_format_read_uint32(file, "Weight", &u32value, 1)) break;
            storage_animation->manifest_info.weight = u32value;

            if(animation_storage_list_contains(
                   animation_list, storage_animation->manifest_info.name)) {
                animation_storage_free_storage_animation(&storage_animation);
            } else {
                StorageAnimationList_push_back(*animation_list, storage_animation);
            }
            storage_animation = NULL;
        } while(1);

        animation_storage_free_storage_animation(&storage_animation);
    } while(0);

    furi_string_free(read_string);
    flipper_format_free(file);

    furi_record_close(RECORD_STORAGE);
}

void animation_storage_fill_animation_list(StorageAnimationList_t* animation_list) {
    furi_assert(sizeof(StorageAnimationList_t) == sizeof(void*));
    furi_assert(!StorageAnimationList_size(*animation_list));

    animation_storage_append_manifest(animation_list, ANIMATION_MANIFEST_FILE);
    animation_storage_append_manifest(animation_list, DESKTOP_PACK_MANIFEST_PATH);

    // add hard-coded animations
    for(size_t i = 0; i < dolphin_internal_size; ++i) {
        StorageAnimationList_push_back(*animation_list, (StorageAnimation*)&dolphin_internal[i]);
    }
}

StorageAnimation* animation_storage_find_animation(const char* name) {
    furi_assert(name);
    furi_assert(strlen(name));
    StorageAnimation* storage_animation = NULL;

    for(size_t i = 0; i < dolphin_blocking_size; ++i) {
        if(!strcmp(dolphin_blocking[i].manifest_info.name, name)) {
            storage_animation = (StorageAnimation*)&dolphin_blocking[i];
            break;
        }
    }

    if(!storage_animation) {
        for(size_t i = 0; i < dolphin_internal_size; ++i) {
            if(!strcmp(dolphin_internal[i].manifest_info.name, name)) {
                storage_animation = (StorageAnimation*)&dolphin_internal[i];
                break;
            }
        }
    }

    /* look through external animations */
    if(!storage_animation) {
        storage_animation = malloc(sizeof(StorageAnimation));
        storage_animation->external = true;
        storage_animation->animation = NULL;
        storage_animation->manifest_info.name = NULL;

        bool result = animation_storage_load_single_manifest_info_from(
            &storage_animation->manifest_info, name, ANIMATION_MANIFEST_FILE);
        if(!result) {
            result = animation_storage_load_single_manifest_info_from(
                &storage_animation->manifest_info, name, DESKTOP_PACK_MANIFEST_PATH);
        }
        if(result) {
            storage_animation->animation = animation_storage_load_animation(name);
            result = !!storage_animation->animation;
        }
        if(!result) {
            animation_storage_free_storage_animation(&storage_animation);
        }
    }

    return storage_animation;
}

StorageAnimation* animation_storage_load_external_animation(const char* name) {
    furi_assert(name);

    BubbleAnimation* animation = animation_storage_load_animation(name);
    if(!animation) return NULL;

    StorageAnimation* storage_animation = malloc(sizeof(StorageAnimation));
    storage_animation->external = true;
    storage_animation->animation = animation;
    storage_animation->manifest_info.name = strdup(name);

    return storage_animation;
}

StorageAnimationManifestInfo* animation_storage_get_meta(StorageAnimation* storage_animation) {
    furi_assert(storage_animation);
    return &storage_animation->manifest_info;
}

const BubbleAnimation*
    animation_storage_get_bubble_animation(StorageAnimation* storage_animation) {
    furi_assert(storage_animation);
    animation_storage_cache_animation(storage_animation);
    return storage_animation->animation;
}

void animation_storage_cache_animation(StorageAnimation* storage_animation) {
    furi_assert(storage_animation);

    if(storage_animation->external) {
        if(!storage_animation->animation) {
            storage_animation->animation =
                animation_storage_load_animation(storage_animation->manifest_info.name);
        } else if(!storage_animation->animation->icon_animation.frames) {
            BubbleAnimation* animation = (BubbleAnimation*)storage_animation->animation;
            if(!animation_storage_reload_frames(storage_animation->manifest_info.name, animation)) {
                animation_storage_free_animation((BubbleAnimation**)&storage_animation->animation);
            }
        }
    }
}

void animation_storage_release_animation_frames(StorageAnimation* storage_animation) {
    furi_assert(storage_animation);

    if(storage_animation->external && storage_animation->animation) {
        animation_storage_free_frames((BubbleAnimation*)storage_animation->animation);
    }
}

static void animation_storage_free_animation(BubbleAnimation** animation) {
    furi_assert(animation);

    if(*animation) {
        animation_storage_free_bubbles(*animation);
        animation_storage_free_frames(*animation);
        if((*animation)->frame_order) {
            free((void*)(*animation)->frame_order);
        }
        free(*animation);
        *animation = NULL;
    }
}

void animation_storage_free_storage_animation(StorageAnimation** storage_animation) {
    furi_assert(storage_animation);
    furi_assert(*storage_animation);

    if((*storage_animation)->external) {
        animation_storage_free_animation((BubbleAnimation**)&(*storage_animation)->animation);

        if((*storage_animation)->manifest_info.name) {
            free((void*)(*storage_animation)->manifest_info.name);
        }
        free(*storage_animation);
    }

    *storage_animation = NULL;
}

static bool animation_storage_cast_align(FuriString* align_str, Align* align) {
    if(!furi_string_cmp(align_str, "Bottom")) {
        *align = AlignBottom;
    } else if(!furi_string_cmp(align_str, "Top")) {
        *align = AlignTop;
    } else if(!furi_string_cmp(align_str, "Left")) {
        *align = AlignLeft;
    } else if(!furi_string_cmp(align_str, "Right")) {
        *align = AlignRight;
    } else if(!furi_string_cmp(align_str, "Center")) {
        *align = AlignCenter;
    } else {
        return false;
    }

    return true;
}

static void animation_storage_free_frames(BubbleAnimation* animation) {
    furi_assert(animation);

    Icon* icon = (Icon*)&animation->icon_animation;
    if(!icon->frames) return;

    AnimationFrameStorage* frame_storage =
        (AnimationFrameStorage*)((uint8_t*)icon->frames - offsetof(AnimationFrameStorage, frames));
    if(!frame_storage->bundled_data) {
        for(int i = 0; i < icon->frame_count; ++i) {
            if(icon->frames[i]) {
                free((void*)icon->frames[i]);
            }
        }
    }

    free(frame_storage);
    FURI_CONST_ASSIGN_PTR(icon->frames, NULL);
}

static bool animation_storage_prepare_icon(
    BubbleAnimation* animation,
    uint8_t frame_count,
    uint8_t width,
    uint8_t height,
    size_t bundled_bytes) {
    const size_t frame_pointers_bytes = frame_count * sizeof(const uint8_t*);
    if(bundled_bytes > (SIZE_MAX - sizeof(AnimationFrameStorage) - frame_pointers_bytes)) {
        return false;
    }
    AnimationFrameStorage* frame_storage = memmgr_heap_alloc_optional(
        sizeof(AnimationFrameStorage) + frame_pointers_bytes + bundled_bytes);
    if(!frame_storage) return false;
    if(bundled_bytes) {
        frame_storage->bundled_data = (const uint8_t*)frame_storage->frames + frame_pointers_bytes;
    }

    Icon* icon = (Icon*)&animation->icon_animation;
    FURI_CONST_ASSIGN(icon->frame_count, frame_count);
    FURI_CONST_ASSIGN(icon->frame_rate, 0);
    FURI_CONST_ASSIGN(icon->height, height);
    FURI_CONST_ASSIGN(icon->width, width);
    FURI_CONST_ASSIGN_PTR(icon->frames, frame_storage->frames);
    return true;
}

static bool animation_storage_frame_data_is_valid(
    const uint8_t* frame,
    size_t frame_size,
    size_t bitmap_size) {
    if(!frame || (frame_size == 0U)) return false;

    if(frame[0] == 0U) {
        return frame_size == (bitmap_size + 1U);
    }

    if(frame_size < 4U) return false;

    uint16_t compressed_size = 0U;
    memcpy(&compressed_size, &frame[2], sizeof(compressed_size));
    return frame_size == (4U + compressed_size);
}

static bool animation_storage_load_frame_bundle(
    Storage* storage,
    const char* name,
    BubbleAnimation* animation,
    uint8_t frame_count,
    uint8_t width,
    uint8_t height) {
    furi_assert(storage);
    furi_assert(name);
    furi_assert(animation);
    furi_assert(!animation->icon_animation.frames);
    furi_assert(frame_count > 0U);

    bool success = false;
    bool bundle_present = false;
    File* file = storage_file_alloc(storage);
    FuriString* filename = furi_string_alloc();
    furi_string_printf(filename, ANIMATION_DIR "/%s/" ANIMATION_FRAMES_FILE, name);

    do {
        if(!storage_file_open(
               file, furi_string_get_cstr(filename), FSAM_READ, FSOM_OPEN_EXISTING)) {
            break;
        }
        bundle_present = true;

        const size_t max_frame_size = ROUND_UP_TO(width, 8) * height + 1U;
        const size_t frame_sizes_bytes = frame_count * sizeof(uint16_t);
        const uint64_t bundle_file_size = storage_file_size(file);
        const uint64_t min_bundle_size =
            sizeof(AnimationFrameBundleHeader) + frame_sizes_bytes + frame_count;
        const uint64_t max_bundle_size = sizeof(AnimationFrameBundleHeader) + frame_sizes_bytes +
                                         (frame_count * max_frame_size);
        if((bundle_file_size < min_bundle_size) || (bundle_file_size > max_bundle_size) ||
           (bundle_file_size > SIZE_MAX)) {
            break;
        }

        if(!animation_storage_prepare_icon(
               animation, frame_count, width, height, (size_t)bundle_file_size)) {
            break;
        }
        Icon* icon = (Icon*)&animation->icon_animation;
        AnimationFrameStorage* frame_storage =
            (AnimationFrameStorage*)((uint8_t*)icon->frames -
                                     offsetof(AnimationFrameStorage, frames));
        uint8_t* bundle = (uint8_t*)frame_storage->bundled_data;
        if(storage_file_read(file, bundle, (size_t)bundle_file_size) != bundle_file_size) break;

        AnimationFrameBundleHeader header;
        memcpy(&header, bundle, sizeof(header));
        if(memcmp(header.magic, animation_frame_bundle_magic, sizeof(header.magic)) != 0) break;
        if((header.version != ANIMATION_FRAME_BUNDLE_VERSION) ||
           (header.frame_count != frame_count) || (header.width != width) ||
           (header.height != height)) {
            break;
        }

        const uint64_t expected_file_size =
            sizeof(header) + frame_sizes_bytes + header.payload_size;
        if((header.payload_size == 0U) || (header.payload_size > (frame_count * max_frame_size)) ||
           (bundle_file_size != expected_file_size)) {
            break;
        }

        const uint8_t* frame_sizes = bundle + sizeof(header);
        uint8_t* payload = bundle + sizeof(header) + frame_sizes_bytes;
        const size_t bitmap_size = ROUND_UP_TO(width, 8) * height;
        size_t checked_payload_size = 0U;
        success = true;
        for(uint8_t i = 0U; i < frame_count; ++i) {
            uint16_t frame_size = 0U;
            memcpy(&frame_size, frame_sizes + (i * sizeof(frame_size)), sizeof(frame_size));
            if((frame_size == 0U) || (frame_size > max_frame_size) ||
               ((checked_payload_size + frame_size) > header.payload_size)) {
                success = false;
                break;
            }
            uint8_t* frame = payload + checked_payload_size;
            if(!animation_storage_frame_data_is_valid(frame, frame_size, bitmap_size)) {
                success = false;
                break;
            }
            FURI_CONST_ASSIGN_PTR(icon->frames[i], frame);
            checked_payload_size += frame_size;
        }
        if(checked_payload_size != header.payload_size) success = false;
    } while(false);

    if(!success && animation->icon_animation.frames) {
        animation_storage_free_frames(animation);
    }
    if(bundle_present && !success) {
        FURI_LOG_W(TAG, "No frames: '%s'", furi_string_get_cstr(filename));
    }

    storage_file_free(file);
    furi_string_free(filename);
    return success;
}

static bool animation_storage_load_frames(
    Storage* storage,
    const char* name,
    BubbleAnimation* animation,
    uint32_t* frame_order,
    uint8_t width,
    uint8_t height) {
    uint16_t frame_order_count = animation->passive_frames + animation->active_frames;

    /* The frames should go in order (0...N), without omissions */
    size_t max_frame_count = 0;
    for(int i = 0; i < frame_order_count; ++i) {
        max_frame_count = MAX(max_frame_count, frame_order[i]);
    }

    if((max_frame_count >= frame_order_count) || (max_frame_count >= 255 /* max uint8_t */)) {
        return false;
    }

    const uint8_t frame_count = max_frame_count + 1U;
    if(animation_storage_load_frame_bundle(storage, name, animation, frame_count, width, height)) {
        return true;
    }

    if(!animation_storage_prepare_icon(animation, frame_count, width, height, 0U)) return false;
    Icon* icon = (Icon*)&animation->icon_animation;

    bool frames_ok = false;
    File* file = storage_file_alloc(storage);
    FuriString* filename;
    filename = furi_string_alloc();
    size_t max_filesize = ROUND_UP_TO(width, 8) * height + 1;
    uint64_t frame_size = 0U;

    for(int i = 0; i < icon->frame_count; ++i) {
        frames_ok = false;
        furi_string_printf(filename, ANIMATION_DIR "/%s/frame_%d.bm", name, i);

        if(!storage_file_open(
               file, furi_string_get_cstr(filename), FSAM_READ, FSOM_OPEN_EXISTING)) {
            FURI_LOG_E(TAG, "Open failed: \'%s\'", furi_string_get_cstr(filename));
            break;
        }

        frame_size = storage_file_size(file);
        if((frame_size == 0U) || (frame_size > max_filesize)) {
            FURI_LOG_E(
                TAG,
                "Size %llu, max %zu (%ux%u)",
                frame_size,
                max_filesize,
                width,
                height);
            storage_file_close(file);
            break;
        }

        FURI_CONST_ASSIGN_PTR(icon->frames[i], memmgr_heap_alloc_optional(frame_size));
        if(!icon->frames[i]) {
            storage_file_close(file);
            break;
        }
        if(storage_file_read(file, (void*)icon->frames[i], frame_size) != frame_size) {
            FURI_LOG_E(TAG, "Read failed: \'%s\'", furi_string_get_cstr(filename));
            storage_file_close(file);
            break;
        }
        storage_file_close(file);
        frames_ok = true;
    }

    if(!frames_ok) {
        FURI_LOG_E(
            TAG,
            "Load \'%s\' fail: %ux%u %lluB",
            furi_string_get_cstr(filename),
            width,
            height,
            frame_size);
        animation_storage_free_frames(animation);
    } else {
        furi_check(animation->icon_animation.frames);
        for(int i = 0; i < animation->icon_animation.frame_count; ++i) {
            furi_check(animation->icon_animation.frames[i]);
        }
    }

    storage_file_free(file);
    furi_string_free(filename);

    return frames_ok;
}

static bool animation_storage_load_bubbles(BubbleAnimation* animation, FlipperFormat* ff) {
    uint32_t u32value;
    FuriString* str;
    str = furi_string_alloc();
    bool success = false;
    furi_assert(!animation->frame_bubble_sequences);

    do {
        if(!flipper_format_read_uint32(ff, "Bubble slots", &u32value, 1)) break;
        if(u32value > 20) break;
        animation->frame_bubble_sequences_count = u32value;
        if(animation->frame_bubble_sequences_count == 0) {
            success = true;
            break;
        }
        animation->frame_bubble_sequences =
            malloc(sizeof(FrameBubble*) * animation->frame_bubble_sequences_count);

        int32_t current_slot = 0;
        for(int i = 0; i < animation->frame_bubble_sequences_count; ++i) {
            FURI_CONST_ASSIGN_PTR(
                animation->frame_bubble_sequences[i], malloc(sizeof(FrameBubble)));
        }

        const FrameBubble* bubble = animation->frame_bubble_sequences[0];
        int8_t index = -1;
        for(;;) {
            if(!flipper_format_read_int32(ff, "Slot", &current_slot, 1)) break;
            if((current_slot != 0) && (index == -1)) break;

            if(current_slot == index) {
                FURI_CONST_ASSIGN_PTR(bubble->next_bubble, malloc(sizeof(FrameBubble)));
                bubble = bubble->next_bubble;
            } else if(current_slot == index + 1) {
                ++index;
                bubble = animation->frame_bubble_sequences[index];
            } else {
                /* slots have to start from 0, be ascending sorted, and
                 * have exact number of slots as specified in "Bubble slots" */
                break;
            }
            if(index >= animation->frame_bubble_sequences_count) break;

            if(!flipper_format_read_uint32(ff, "X", &u32value, 1)) break;
            FURI_CONST_ASSIGN(bubble->bubble.x, u32value);
            if(!flipper_format_read_uint32(ff, "Y", &u32value, 1)) break;
            FURI_CONST_ASSIGN(bubble->bubble.y, u32value);

            if(!flipper_format_read_string(ff, "Text", str)) break;
            if(furi_string_size(str) > 100) break;

            furi_string_replace_all(str, "\\n", "\n");

            FURI_CONST_ASSIGN_PTR(bubble->bubble.text, strdup(furi_string_get_cstr(str)));

            if(!flipper_format_read_string(ff, "AlignH", str)) break;
            if(!animation_storage_cast_align(str, (Align*)&bubble->bubble.align_h)) break;
            if(!flipper_format_read_string(ff, "AlignV", str)) break;
            if(!animation_storage_cast_align(str, (Align*)&bubble->bubble.align_v)) break;

            if(!flipper_format_read_uint32(ff, "StartFrame", &u32value, 1)) break;
            FURI_CONST_ASSIGN(bubble->start_frame, u32value);
            if(!flipper_format_read_uint32(ff, "EndFrame", &u32value, 1)) break;
            FURI_CONST_ASSIGN(bubble->end_frame, u32value);
        }
        success = (index + 1) == animation->frame_bubble_sequences_count;
    } while(0);

    if(!success) {
        if(animation->frame_bubble_sequences) {
            FURI_LOG_E(TAG, "Bubbles load failed");
            animation_storage_free_bubbles(animation);
        }
    }

    furi_string_free(str);
    return success;
}

static BubbleAnimation* animation_storage_load_animation(const char* name) {
    furi_assert(name);
    BubbleAnimation* animation = calloc(1, sizeof(BubbleAnimation));

    uint32_t height = 0;
    uint32_t width = 0;
    uint32_t* u32array = NULL;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    /* Forbid skipping fields */
    flipper_format_set_strict_mode(ff, true);
    FuriString* str;
    str = furi_string_alloc();
    bool success = false;
    do {
        uint32_t u32value;

        if(FSE_OK != storage_sd_status(storage)) break;

        furi_string_printf(str, ANIMATION_DIR "/%s/" ANIMATION_META_FILE, name);
        if(!flipper_format_file_open_existing(ff, furi_string_get_cstr(str))) break;
        if(!flipper_format_read_header(ff, str, &u32value)) break;
        if(furi_string_cmp_str(str, "Flipper Animation")) break;

        if(!flipper_format_read_uint32(ff, "Width", &width, 1)) break;
        if(!flipper_format_read_uint32(ff, "Height", &height, 1)) break;

        if(!flipper_format_read_uint32(ff, "Passive frames", &u32value, 1)) break;
        animation->passive_frames = u32value;
        if(!flipper_format_read_uint32(ff, "Active frames", &u32value, 1)) break;
        animation->active_frames = u32value;

        uint8_t frames = animation->passive_frames + animation->active_frames;
        uint32_t count = 0;
        if(!flipper_format_get_value_count(ff, "Frames order", &count)) break;
        if(count != frames) {
            FURI_LOG_E(TAG, "Bad frame order");
            break;
        }
        u32array = malloc(sizeof(uint32_t) * frames);
        if(!flipper_format_read_uint32(ff, "Frames order", u32array, frames)) break;
        animation->frame_order = malloc(sizeof(uint8_t) * frames);
        for(int i = 0; i < frames; ++i) {
            FURI_CONST_ASSIGN(animation->frame_order[i], u32array[i]);
        }

        /* passive and active frames must be loaded up to this point */
        if(!animation_storage_load_frames(storage, name, animation, u32array, width, height))
            break;

        if(!flipper_format_read_uint32(ff, "Active cycles", &u32value, 1)) break; //-V779
        animation->active_cycles = u32value;
        if(!flipper_format_read_uint32(ff, "Frame rate", &u32value, 1)) break;
        FURI_CONST_ASSIGN(animation->icon_animation.frame_rate, u32value);
        if(!flipper_format_read_uint32(ff, "Duration", &u32value, 1)) break;
        animation->duration = u32value;
        if(!flipper_format_read_uint32(ff, "Active cooldown", &u32value, 1)) break;
        animation->active_cooldown = u32value;

        if(!animation_storage_load_bubbles(animation, ff)) break;
        success = true;
    } while(0);

    furi_string_free(str);
    flipper_format_free(ff);
    if(u32array) {
        free(u32array);
    }

    if(!success) { //-V547
        animation_storage_free_animation(&animation);
    }

    return animation;
}

static bool animation_storage_reload_frames(const char* name, BubbleAnimation* animation) {
    furi_assert(name);
    furi_assert(animation);
    furi_assert(!animation->icon_animation.frames);
    furi_assert(animation->frame_order);

    const uint16_t frame_order_count = animation->passive_frames + animation->active_frames;
    furi_assert(frame_order_count > 0U);
    const uint8_t frame_rate = animation->icon_animation.frame_rate;
    uint32_t* frame_order = malloc(sizeof(uint32_t) * frame_order_count);
    for(uint16_t i = 0U; i < frame_order_count; ++i) {
        frame_order[i] = animation->frame_order[i];
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    const bool success = (storage_sd_status(storage) == FSE_OK) &&
                         animation_storage_load_frames(
                             storage,
                             name,
                             animation,
                             frame_order,
                             animation->icon_animation.width,
                             animation->icon_animation.height);
    furi_record_close(RECORD_STORAGE);

    if(success) {
        FURI_CONST_ASSIGN(animation->icon_animation.frame_rate, frame_rate);
    }
    free(frame_order);
    return success;
}

static void animation_storage_free_bubbles(BubbleAnimation* animation) {
    if(!animation->frame_bubble_sequences) return;

    for(int i = 0; i < animation->frame_bubble_sequences_count;) {
        const FrameBubble* const* bubble = &animation->frame_bubble_sequences[i];

        if((*bubble) == NULL) break;

        while((*bubble)->next_bubble != NULL) {
            bubble = &(*bubble)->next_bubble;
        }

        if((*bubble)->bubble.text) {
            free((void*)(*bubble)->bubble.text);
        }
        if((*bubble) == animation->frame_bubble_sequences[i]) {
            ++i;
        }
        free((void*)*bubble);
        FURI_CONST_ASSIGN_PTR(*bubble, NULL);
    }
    free((void*)animation->frame_bubble_sequences);
    animation->frame_bubble_sequences = NULL;
}
