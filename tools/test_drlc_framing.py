#!/usr/bin/env python3
"""Stdlib unit tests for NightDriver DRLC framing and #917 name-based restore."""

import json
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nightdriver_client as ndc


def make_drlc_frame(width, height, num_pixels, seed=0):
    """Build a DRLC header + deterministic RGB pixel payload."""
    header = b"DRLC" + struct.pack("<II", width, height)
    pixels = bytearray(num_pixels * 3)
    for i in range(num_pixels):
        pixels[i * 3] = (seed + i) & 0xFF
        pixels[i * 3 + 1] = (seed * 3 + i) & 0xFF
        pixels[i * 3 + 2] = (seed * 7 + i) & 0xFF
    return header + bytes(pixels)


def make_client(stream_bytes, is_hex_display=None):
    client = ndc.ColorClient("127.0.0.1", is_hex_display=is_hex_display)
    client.internal_buffer = bytearray(stream_bytes)
    return client


class TestDRLCFraming(unittest.TestCase):
    def test_auto_detect_19x19_hex_271px(self):
        stream = make_drlc_frame(19, 19, 271, seed=1) + make_drlc_frame(19, 19, 271, seed=2)
        client = make_client(stream, is_hex_display=None)
        frames = client.capture_frames(duration_seconds=0.2)
        self.assertTrue(client.is_hex_display)
        self.assertEqual(len(frames), 2)
        self.assertEqual(len(frames[0]["pixels"]), 271)
        self.assertEqual(len(frames[1]["pixels"]), 271)
        self.assertEqual(frames[0]["pixels"][0], (1, 3, 7))
        self.assertEqual(frames[1]["pixels"][0], (2, 6, 14))

    def test_auto_detect_19x19_rect_361px(self):
        stream = make_drlc_frame(19, 19, 361, seed=5) + make_drlc_frame(19, 19, 361, seed=9)
        client = make_client(stream, is_hex_display=None)
        frames = client.capture_frames(duration_seconds=0.2)
        self.assertFalse(client.is_hex_display)
        self.assertEqual(len(frames), 2)
        self.assertEqual(len(frames[0]["pixels"]), 361)
        self.assertEqual(frames[1]["pixels"][0], (9, 27, 63))

    def test_271x1_strip_explicit_non_hex(self):
        stream = make_drlc_frame(271, 1, 271, seed=4) + make_drlc_frame(271, 1, 271, seed=8)
        client = make_client(stream, is_hex_display=False)
        frames = client.capture_frames(duration_seconds=0.2)
        self.assertFalse(client.is_hex_display)
        self.assertEqual(len(frames), 2)
        self.assertEqual(frames[0]["width"], 271)
        self.assertEqual(frames[0]["height"], 1)
        self.assertEqual(len(frames[0]["pixels"]), 271)

    def test_64x64_matrix_multi_frame_alignment(self):
        stream = make_drlc_frame(64, 64, 4096, seed=10) + make_drlc_frame(64, 64, 4096, seed=20)
        client = make_client(stream, is_hex_display=None)
        frames = client.capture_frames(duration_seconds=0.2)
        self.assertFalse(client.is_hex_display)
        self.assertEqual(len(frames), 2)
        self.assertEqual(len(frames[0]["pixels"]), 4096)
        self.assertEqual(frames[0]["pixels"][0], (10, 30, 70))
        self.assertEqual(frames[1]["pixels"][0], (20, 60, 140))

    def test_resync_past_leading_garbage(self):
        stream = b"\x00\xffNOISE" + make_drlc_frame(4, 4, 16, seed=3)
        client = make_client(stream, is_hex_display=False)
        frames = client.capture_frames(duration_seconds=0.2)
        self.assertEqual(len(frames), 1)
        self.assertEqual(frames[0]["pixels"][0], (3, 9, 21))

    def test_explicit_hex_flag_preserved(self):
        stream = make_drlc_frame(19, 19, 271, seed=11)
        client = make_client(stream, is_hex_display=True)
        frames = client.capture_frames(duration_seconds=0.2)
        self.assertTrue(client.is_hex_display)
        self.assertEqual(len(frames), 1)
        self.assertEqual(len(frames[0]["pixels"]), 271)

    def test_fragmented_queue_assembly_hex_auto_detect(self):
        stream = make_drlc_frame(19, 19, 271, seed=1) + make_drlc_frame(19, 19, 271, seed=2)
        client = make_client(b"", is_hex_display=None)
        # Split across DRLC magic (bytes 0..2 / 2..6), dimensions, and RGB payload.
        cut_points = [2, 6, 15, 200, len(stream) // 2 + 1, len(stream) - 7, len(stream)]
        prev = 0
        for cut in cut_points:
            client.data_queue.put(stream[prev:cut])
            prev = cut
        frames = client.capture_frames(duration_seconds=0.5)
        self.assertTrue(client.is_hex_display)
        self.assertEqual(len(frames), 2)
        self.assertEqual(frames[0]["pixels"][0], (1, 3, 7))
        self.assertEqual(frames[1]["pixels"][0], (2, 6, 14))

    def test_fragmented_queue_assembly_rect_64x64(self):
        stream = make_drlc_frame(64, 64, 4096, seed=10) + make_drlc_frame(64, 64, 4096, seed=20)
        client = make_client(b"", is_hex_display=None)
        # Split inside DRLC magic, width/height, and mid-pixel RGB boundary.
        chunk_sizes = [1, 2, 3, 5, 11, 500, 1023]
        pos = 0
        idx = 0
        while pos < len(stream):
            step = chunk_sizes[idx % len(chunk_sizes)]
            client.data_queue.put(stream[pos:pos + step])
            pos += step
            idx += 1
        frames = client.capture_frames(duration_seconds=0.5)
        self.assertFalse(client.is_hex_display)
        self.assertEqual(len(frames), 2)
        self.assertEqual(len(frames[0]["pixels"]), 4096)
        self.assertEqual(frames[0]["pixels"][0], (10, 30, 70))
        self.assertEqual(frames[1]["pixels"][0], (20, 60, 140))

    def test_read_latest_frame_drops_backlog_and_preserves_partial(self):
        f1 = make_drlc_frame(4, 4, 16, seed=1)
        f2 = make_drlc_frame(4, 4, 16, seed=2)
        f3 = make_drlc_frame(4, 4, 16, seed=3)
        # First two frames complete, third frame cut mid-payload.
        split = 20
        client = make_client(f1 + f2 + f3[:split], is_hex_display=False)

        latest = client.read_latest_frame(timeout_seconds=0.05)
        self.assertIsNotNone(latest)
        self.assertEqual(latest["pixels"][0], (2, 6, 14))

        # Feed the rest of frame 3; it should assemble cleanly with the preserved prefix.
        client.data_queue.put(f3[split:])
        next_latest = client.read_latest_frame(timeout_seconds=0.05)
        self.assertIsNotNone(next_latest)
        self.assertEqual(next_latest["pixels"][0], (3, 9, 21))

    def test_read_latest_frame_fragmented_across_header(self):
        f1 = make_drlc_frame(8, 8, 64, seed=7)
        client = make_client(b"", is_hex_display=False)
        for chunk in (f1[:2], f1[2:6], f1[6:15], f1[15:]):
            client.data_queue.put(chunk)
        latest = client.read_latest_frame(timeout_seconds=0.2)
        self.assertIsNotNone(latest)
        self.assertEqual(len(latest["pixels"]), 64)
        self.assertEqual(latest["pixels"][0], (7, 21, 49))


class FakeRestClient:
    def __init__(self, effects_response):
        self.effects_response = effects_response
        self.applied_settings = None
        self.applied_effects = []

    def get_effects(self):
        return self.effects_response

    def set_settings(self, settings):
        self.applied_settings = settings

    def set_effect_settings(self, index, settings):
        self.applied_effects.append((index, settings))


class TestRestoreConfiguration(unittest.TestCase):
    def _run_restore(self, client, config):
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as tf:
            json.dump(config, tf)
            path = tf.name
        try:
            ndc.restore_configuration(client, path)
        finally:
            os.unlink(path)

    def test_matches_by_case_insensitive_name_when_indices_shift(self):
        live = {"Effects": [{"name": "Fire"}, {"name": "Plasma"}, {"name": "Rain"}]}
        backup = {
            "effects": [
                {"name": "rain", "settings": {"speed": 2}},
                {"name": "FIRE", "settings": {"heat": 90}},
            ]
        }
        client = FakeRestClient(live)
        self._run_restore(client, backup)
        self.assertEqual(client.applied_effects, [(2, {"speed": 2}), (0, {"heat": 90})])

    def test_failed_get_effects_exits_nonzero(self):
        client = FakeRestClient(None)
        backup = {"effects": [{"name": "Fire", "settings": {"heat": 50}}]}
        with self.assertRaises(SystemExit) as ctx:
            self._run_restore(client, backup)
        self.assertEqual(ctx.exception.code, 1)
        self.assertEqual(client.applied_effects, [])

    def test_skips_duplicate_backup_names(self):
        live = {"Effects": [{"name": "Fire"}, {"name": "Rain"}]}
        backup = {
            "effects": [
                {"name": "Fire", "settings": {"heat": 10}},
                {"name": "fire", "settings": {"heat": 99}},
                {"name": "Rain", "settings": {"speed": 3}},
            ]
        }
        client = FakeRestClient(live)
        self._run_restore(client, backup)
        self.assertEqual(client.applied_effects, [(1, {"speed": 3})])

    def test_skips_ambiguous_live_and_missing_effects(self):
        live = {"Effects": [{"name": "Dup"}, {"name": "dup"}, {"name": "Good"}]}
        backup = {
            "effects": [
                {"name": "Dup", "settings": {"a": 1}},
                {"name": "Missing", "settings": {"b": 2}},
                {"name": "Good", "settings": {"c": 3}},
            ]
        }
        client = FakeRestClient(live)
        self._run_restore(client, backup)
        self.assertEqual(client.applied_effects, [(2, {"c": 3})])


if __name__ == "__main__":
    unittest.main()
