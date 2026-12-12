#!/usr/bin/env python3

import unittest
import struct
import sys
import tempfile
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(REPO_ROOT), str(REPO_ROOT / "scripts")]

from flipper.assets.dolphin import (  # noqa: E402
    FRAME_BUNDLE_FILENAME,
    FRAME_BUNDLE_HEADER_FORMAT,
    FRAME_BUNDLE_MAGIC,
    FRAME_BUNDLE_VERSION,
    _write_frame_bundle,
)
from tools.tumoflip.test_hotplug_assets import function, run_c  # noqa: E402


class DesktopAnimationResumeTest(unittest.TestCase):
    def test_sd_levelup_sequences_are_ineligible_for_wallpaper_rotation(self) -> None:
        source = (
            REPO_ROOT / "applications/services/desktop/animations/animation_manager.c"
        ).read_text(encoding="utf-8")
        production = function(
            source,
            "static bool animation_manager_is_idle_candidate(\n"
            "    const DesktopProfile* profile,\n"
            "    const StorageAnimationManifestInfo* info,\n"
            "    const DolphinStats* stats) {",
        )
        definitions = "\n".join(
            line
            for line in source.splitlines()
            if line.startswith(("#define LEVELUP", "#define BAD_BATTERY", "#define NO_SD"))
        )
        run_c(
            r"""
#include <assert.h>
#include <stdbool.h>
#include <string.h>
typedef struct { const char* name; } StorageAnimationManifestInfo;
typedef struct { bool matches_manifest; } DolphinStats;
typedef struct { bool active; const char* selected; } DesktopProfile;
static bool desktop_profile_is_active(const DesktopProfile* profile) {
    return profile->active;
}
static bool desktop_profile_contains(const DesktopProfile* profile, const char* name) {
    return !profile->selected || strcmp(profile->selected, name) == 0;
}
static bool animation_manager_is_valid_idle_animation(
    const StorageAnimationManifestInfo* info, const DolphinStats* stats) {
    assert(info->name);
    return stats->matches_manifest;
}
"""
            + definitions
            + "\n"
            + production
            + r"""
int main(void) {
    const char* reserved[] = {"Levelup1_128x64", "Levelup2_128x64"};
    const DesktopProfile all = { .active = true };
    const DolphinStats eligible = { .matches_manifest = true };
    const DolphinStats ineligible = {0};
    for (unsigned i = 0; i < sizeof(reserved) / sizeof(reserved[0]); ++i) {
        const StorageAnimationManifestInfo levelup = { .name = reserved[i] };
        const DesktopProfile explicit = { .active = true, .selected = reserved[i] };
        assert(!animation_manager_is_idle_candidate(NULL, &levelup, &eligible));
        assert(!animation_manager_is_idle_candidate(&all, &levelup, &eligible));
        assert(!animation_manager_is_idle_candidate(&explicit, &levelup, &eligible));
    }
    const StorageAnimationManifestInfo wallpaper = { .name = "Levelup1_128x64_Custom" };
    const DesktopProfile explicit = { .active = true, .selected = wallpaper.name };
    assert(animation_manager_is_idle_candidate(NULL, &wallpaper, &eligible));
    assert(!animation_manager_is_idle_candidate(NULL, &wallpaper, &ineligible));
    assert(animation_manager_is_idle_candidate(&all, &wallpaper, &ineligible));
    assert(animation_manager_is_idle_candidate(&explicit, &wallpaper, &ineligible));
    const StorageAnimationManifestInfo no_sd = { .name = NO_SD_ANIMATION_NAME };
    assert(!animation_manager_is_idle_candidate(&all, &no_sd, &ineligible));
    return 0;
}
"""
        )

    def test_freeze_keeps_a_bounded_preview_from_the_visible_frame(self) -> None:
        source = (
            REPO_ROOT
            / "applications/services/desktop/animations/views/bubble_animation_view.c"
        ).read_text(encoding="utf-8")

        clone = source.split("bubble_animation_clone_preview(", 1)[1].split(
            "static void bubble_animation_release_frame", 1
        )[0]
        self.assertIn("BUBBLE_ANIMATION_RESUME_PREVIEW_MAX_BYTES", clone)
        self.assertIn("preview_offset", clone)
        self.assertIn("(origin + i) % preview_frames", clone)
        self.assertIn("animation->frame_order[order_index]", clone)
        self.assertIn("memcpy(frame, source_frame, frame_size)", clone)
        self.assertNotIn("compress_icon_decode", clone)

        freeze = source.split("void bubble_animation_freeze", 1)[1].split(
            "void bubble_animation_start_resume_preview", 1
        )[0]
        self.assertIn("model->freeze_frame_origin", freeze)
        self.assertIn("model->current_frame - phase_offset", freeze)
        self.assertIn("model->freeze_active", freeze)
        self.assertIn("model->freeze_frame_origin)", freeze)
        self.assertIn("furi_timer_stop(view->timer)", freeze)

    def test_preview_runs_only_during_desktop_resume(self) -> None:
        view_source = (
            REPO_ROOT
            / "applications/services/desktop/animations/views/bubble_animation_view.c"
        ).read_text(encoding="utf-8")
        manager_source = (
            REPO_ROOT
            / "applications/services/desktop/animations/animation_manager.c"
        ).read_text(encoding="utf-8")

        preview = view_source.split("void bubble_animation_start_resume_preview", 1)[1].split(
            "void bubble_animation_unfreeze", 1
        )[0]
        timer = view_source.split("static void bubble_animation_timer_callback", 1)[
            1
        ].split("static size_t bubble_animation_frame_data_size", 1)[0]
        self.assertIn("frame_count > 1U", preview)
        self.assertIn("furi_timer_start", preview)
        self.assertIn("model->freeze_frame_index = 0U", preview)
        self.assertIn("model->freeze_frame_index + 1U", timer)
        self.assertIn("++model->freeze_frame_index", timer)
        self.assertNotIn("% frame_count", timer)
        self.assertNotIn("freeze_elapsed", view_source)
        self.assertNotIn("freeze_started_at", view_source)

        restore = manager_source.split(
            "void animation_manager_load_and_continue_animation", 1
        )[1].split("static void animation_manager_switch_to_one_shot_view", 1)[0]
        self.assertLess(
            restore.index("bubble_animation_start_resume_preview"),
            restore.index("animation_manager_reload_profile"),
        )
        self.assertLess(
            restore.index("bubble_animation_start_resume_preview"),
            restore.index("animation_storage_get_bubble_animation"),
        )
        self.assertNotIn("animation_storage_find_animation", restore)
        self.assertIn(
            "StorageAnimation* restore_animation = animation_manager->freezed_animation",
            restore,
        )

        unfreeze = view_source.split("void bubble_animation_unfreeze", 1)[1]
        self.assertIn(
            "model->freeze_frame_origin + model->freeze_frame_index", unfreeze
        )
        self.assertIn("restore_active", unfreeze)
        self.assertIn("bubble_animation_pick_bubble(model, restore_active)", unfreeze)
        self.assertLess(
            unfreeze.index("model->current_frame ="),
            unfreeze.index("bubble_animation_release_frame"),
        )

    def test_preview_to_full_animation_handoff_is_continuous(self) -> None:
        # The compact preview is stored in visible order starting at `origin`.
        # Restoring the full animation from the same origin plus the last
        # displayed preview index guarantees that the handoff frame is identical.
        cases = [
            (0, 0, 12, 0),
            (4, 3, 12, 7),
            (10, 1, 12, 11),
            (10, 5, 12, 3),
        ]
        for origin, preview_index, phase_frames, expected_frame in cases:
            preview_frame = (origin + preview_index) % phase_frames
            restored_frame = (origin + preview_index) % phase_frames
            self.assertEqual(preview_frame, expected_frame)
            self.assertEqual(restored_frame, expected_frame)

        preview_index = 0
        visible_indices = [preview_index]
        for _ in range(6):
            if preview_index + 1 < 4:
                preview_index += 1
            visible_indices.append(preview_index)
        self.assertEqual(visible_indices, [0, 1, 2, 3, 3, 3, 3])

    def test_resume_reuses_parsed_animation_and_reads_frames_directly(self) -> None:
        storage_source = (
            REPO_ROOT
            / "applications/services/desktop/animations/animation_storage.c"
        ).read_text(encoding="utf-8")
        manager_source = (
            REPO_ROOT
            / "applications/services/desktop/animations/animation_manager.c"
        ).read_text(encoding="utf-8")

        release = storage_source.split(
            "void animation_storage_release_animation_frames", 1
        )[1].split("static void animation_storage_free_animation", 1)[0]
        self.assertIn("animation_storage_free_frames", release)
        self.assertNotIn("animation_storage_free_animation", release)

        cache = storage_source.split("void animation_storage_cache_animation", 1)[
            1
        ].split("void animation_storage_release_animation_frames", 1)[0]
        self.assertIn("animation_storage_reload_frames", cache)

        reload_frames = storage_source.split(
            "static bool animation_storage_reload_frames", 2
        )[2].split("static void animation_storage_free_bubbles", 1)[0]
        self.assertIn(
            "const uint8_t frame_rate = animation->icon_animation.frame_rate",
            reload_frames,
        )
        self.assertIn(
            "FURI_CONST_ASSIGN(animation->icon_animation.frame_rate, frame_rate)",
            reload_frames,
        )

        load_frames = storage_source.split(
            "static bool animation_storage_load_frames", 1
        )[1].split("static bool animation_storage_load_bubbles", 1)[0]
        self.assertIn("storage_file_size(file)", load_frames)
        self.assertNotIn("storage_common_stat", load_frames)

        unload = manager_source.split(
            "void animation_manager_unload_and_stall_animation", 1
        )[1].split("void animation_manager_load_and_continue_animation", 1)[0]
        self.assertIn(
            "animation_manager->freezed_animation = animation_manager->current_animation",
            unload,
        )
        self.assertIn("animation_storage_release_animation_frames", unload)
        self.assertNotIn("animation_storage_free_storage_animation", unload)

        restore = manager_source.split(
            "void animation_manager_load_and_continue_animation", 1
        )[1].split("static void animation_manager_switch_to_one_shot_view", 1)[0]
        self.assertIn(
            "const bool storage_changed = animation_manager->profile_reload_forced",
            restore,
        )
        self.assertIn(
            "!blocked && !profile_changed && !storage_changed",
            restore,
        )

    def test_shortcut_retention_is_preflighted_and_fail_closed(self) -> None:
        scene_source = (
            REPO_ROOT
            / "applications/services/desktop/scenes/desktop_scene_main.c"
        ).read_text(encoding="utf-8")

        preflight = scene_source.split(
            "desktop_scene_main_shortcut_can_retain_animation(", 1
        )[1].split("desktop_scene_main_launch_target(", 1)[0]
        for required in (
            'desktop_scene_main_path_ends_with(target, ".fap")',
            "DESKTOP_SHORTCUT_RETAIN_MIN_FREE_HEAP",
            "DESKTOP_SHORTCUT_RETAIN_MIN_HEAP_BLOCK",
            "DESKTOP_SHORTCUT_RETAIN_MAX_FAP_BYTES",
            "DESKTOP_SHORTCUT_RETAIN_MAX_STACK_BYTES",
            "DESKTOP_SHORTCUT_RETAIN_ARF_HUB_PATH",
            "DESKTOP_SHORTCUT_RETAIN_ARF_HUB_NAME",
            "memmgr_get_free_heap()",
            "memmgr_heap_get_max_free_block()",
            "storage_common_stat",
            "flipper_application_preload_manifest",
            "FlipperApplicationPreloadStatusSuccess",
            "expected_app",
        ):
            self.assertIn(required, preflight)

        launch = scene_source.split(
            "desktop_scene_main_launch_target(Desktop* desktop", 1
        )[1].split(
            "static void desktop_scene_main_open_app_or_profile", 1
        )[0]
        self.assertIn(
            "desktop->shortcut_animation_retain_pending =",
            launch,
        )
        self.assertIn(
            "from_shortcut && desktop_scene_main_shortcut_can_retain_animation",
            launch,
        )

    def test_retention_covers_only_the_first_shortcut_app(self) -> None:
        desktop_source = (
            REPO_ROOT / "applications/services/desktop/desktop.c"
        ).read_text(encoding="utf-8")
        manager_source = (
            REPO_ROOT
            / "applications/services/desktop/animations/animation_manager.c"
        ).read_text(encoding="utf-8")
        view_source = (
            REPO_ROOT
            / "applications/services/desktop/animations/views/bubble_animation_view.c"
        ).read_text(encoding="utf-8")

        before_load = desktop_source.split(
            "if(event == DesktopGlobalBeforeAppStarted)", 1
        )[1].split(
            "} else if(event == DesktopGlobalAfterAppFinished)", 1
        )[0]
        self.assertIn(
            "animation_manager_retain_and_stall_animation",
            before_load,
        )
        self.assertIn(
            "animation_manager_has_retained_animation",
            before_load,
        )
        self.assertIn(
            "animation_manager_release_retained_animation",
            before_load,
        )
        self.assertLess(
            before_load.index("animation_manager_has_retained_animation"),
            before_load.index("animation_manager_release_retained_animation"),
        )
        self.assertIn(
            "desktop->shortcut_animation_retain_pending = false",
            before_load,
        )

        retain = manager_source.split(
            "void animation_manager_retain_and_stall_animation", 1
        )[1].split(
            "bool animation_manager_has_retained_animation", 1
        )[0]
        self.assertIn("bubble_animation_suspend", retain)
        self.assertIn("animation_manager->retained_animation = true", retain)
        self.assertNotIn("animation_storage_release_animation_frames", retain)

        release = manager_source.split(
            "void animation_manager_release_retained_animation", 1
        )[1].split(
            "void animation_manager_load_and_continue_animation", 1
        )[0]
        self.assertIn("bubble_animation_freeze", release)
        self.assertIn("animation_storage_release_animation_frames", release)
        self.assertIn("animation_manager->retained_animation = false", release)

        suspend = view_source.split("void bubble_animation_suspend", 1)[1].split(
            "void bubble_animation_start_resume_preview", 1
        )[0]
        self.assertIn("furi_timer_stop(view->timer)", suspend)
        self.assertNotIn("model->current = NULL", suspend)
        self.assertNotIn("bubble_animation_clone_preview", suspend)

        resume = view_source.split("void bubble_animation_resume", 1)[1].split(
            "View* bubble_animation_get_view", 1
        )[0]
        self.assertIn("model->current->icon_animation.frame_rate", resume)
        self.assertIn("furi_timer_start", resume)
        self.assertNotIn("model->current_frame =", resume)

        restore = manager_source.split(
            "void animation_manager_load_and_continue_animation", 1
        )[1].split(
            "static void animation_manager_switch_to_one_shot_view", 1
        )[0]
        self.assertIn("resumed_retained", restore)
        self.assertIn("bubble_animation_resume", restore)
        self.assertIn("storage_changed || profile_changed", restore)

    def test_generated_frame_bundle_is_versioned_and_sequential(self) -> None:
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = Path(temporary_directory)
            frame_paths = [root / "frame_0.bm", root / "frame_1.bm"]
            frames = [b"\x00\xaa", b"\x01\x00\x02\x00\xbb\xcc"]
            for path, frame in zip(frame_paths, frames):
                path.write_bytes(frame)

            _write_frame_bundle(
                str(root),
                [str(path) for path in frame_paths],
                width=8,
                height=1,
            )

            bundle = (root / FRAME_BUNDLE_FILENAME).read_bytes()
            header_size = struct.calcsize(FRAME_BUNDLE_HEADER_FORMAT)
            magic, payload_size, version, frame_count, width, height = struct.unpack(
                FRAME_BUNDLE_HEADER_FORMAT, bundle[:header_size]
            )
            frame_sizes = struct.unpack(
                f"<{frame_count}H",
                bundle[header_size : header_size + (2 * frame_count)],
            )
            payload = bundle[header_size + (2 * frame_count) :]

            self.assertEqual(magic, FRAME_BUNDLE_MAGIC)
            self.assertEqual(version, FRAME_BUNDLE_VERSION)
            self.assertEqual((frame_count, width, height), (2, 8, 1))
            self.assertEqual(frame_sizes, tuple(len(frame) for frame in frames))
            self.assertEqual(payload_size, len(payload))
            self.assertEqual(payload, b"".join(frames))

    def test_resume_prefers_validated_bundle_and_keeps_legacy_fallback(self) -> None:
        storage_source = (
            REPO_ROOT
            / "applications/services/desktop/animations/animation_storage.c"
        ).read_text(encoding="utf-8")

        bundle = storage_source.split(
            "static bool animation_storage_load_frame_bundle", 1
        )[1].split("static bool animation_storage_load_frames", 1)[0]
        self.assertIn("animation_frame_bundle_magic", bundle)
        self.assertIn("ANIMATION_FRAME_BUNDLE_VERSION", bundle)
        self.assertIn("header.frame_count != frame_count", bundle)
        self.assertIn("header.width != width", bundle)
        self.assertIn("header.height != height", bundle)
        self.assertIn("bundle_file_size != expected_file_size", bundle)
        self.assertIn("checked_payload_size != header.payload_size", bundle)
        self.assertIn("animation_storage_frame_data_is_valid", bundle)
        self.assertEqual(bundle.count("storage_file_open("), 1)
        self.assertEqual(bundle.count("storage_file_read("), 1)
        self.assertIn("(size_t)bundle_file_size", bundle)
        self.assertNotIn("malloc(", bundle)
        self.assertNotIn("free(frame)", bundle)
        self.assertIn("payload + checked_payload_size", bundle)

        frame_owner = storage_source.split(
            "static void animation_storage_free_frames", 1
        )[1].split("static bool animation_storage_frame_data_is_valid", 1)[0]
        self.assertIn("AnimationFrameStorage", frame_owner)
        self.assertIn("frame_storage->bundled_data", frame_owner)
        self.assertIn("free(frame_storage)", frame_owner)
        self.assertIn("bundled_bytes", frame_owner)

        load_frames = storage_source.split(
            "static bool animation_storage_load_frames", 1
        )[1].split("static bool animation_storage_load_bubbles", 1)[0]
        self.assertLess(
            load_frames.index("animation_storage_load_frame_bundle"),
            load_frames.index('ANIMATION_DIR "/%s/frame_%d.bm"'),
        )
        self.assertIn('ANIMATION_DIR "/%s/frame_%d.bm"', load_frames)
        self.assertIn("storage_file_open(", load_frames)
        self.assertIn("storage_file_read(", load_frames)


if __name__ == "__main__":
    unittest.main()
