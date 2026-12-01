#pragma once
#include <saved_struct.h>

/* Share the cold exact-size/checksum path without weakening any file contract. */
#if defined(__GNUC__) && !defined(__clang__)
#define DESKTOP_SAVED_COLD __attribute__((noinline, noclone, unused))
#else
#define DESKTOP_SAVED_COLD __attribute__((noinline, unused))
#endif
static bool DESKTOP_SAVED_COLD desktop_panel_read_saved(
    const char* path,
    void* record,
    size_t expected_size,
    uint8_t expected_magic,
    uint8_t expected_version) {
    uint8_t magic, version;
    size_t size;
    return saved_struct_get_metadata(path, &magic, &version, &size) && magic == expected_magic &&
           version == expected_version && size == expected_size &&
           saved_struct_load(path, record, expected_size, magic, version);
}
#undef DESKTOP_SAVED_COLD
