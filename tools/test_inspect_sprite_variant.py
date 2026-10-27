#!/usr/bin/env python3
"""Exercise the complete two-bundle sprite inspector with small PNG fixtures."""

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

from PIL import Image


class SpriteVariantInspectorTests(unittest.TestCase):
    def setUp(self):
        executable = os.environ.get("AY2D_SPRITE_CLIP_INSPECT")
        if not executable or not Path(executable).is_file():
            self.skipTest("set AY2D_SPRITE_CLIP_INSPECT to the built CLI")
        self.executable = executable
        temporary = tempfile.TemporaryDirectory(prefix="ay-inspect-variant-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.source = self.root / "source"
        self.variant = self.root / "variant"
        self.source.mkdir()
        self.variant.mkdir()
        for root, size in ((self.source, 2), (self.variant, 4)):
            Image.new("RGBA", (size, size), (255, 255, 255, 255)).save(
                root / "page.png")
            document = {
                "format": "AliyatSpriteClips2D", "version": 1,
                "pages": [{"texture": "page.png", "width": size,
                           "height": size}],
                "clips": [{"name": "idle", "loop": True,
                           "frames": [{"page": 0,
                                       "rect": [0, 0, size, size],
                                       "canvas": [size, size],
                                       "trim": [0, 0],
                                       "pivot": [size // 2, size // 2],
                                       "durationMs": 100,
                                       "cues": ["blink"]}]}]}
            (root / "actor.spc").write_text(
                json.dumps(document), encoding="utf-8")
            routes = {"format": "AliyatSpriteClipRoutes2D", "version": 2,
                      "clipDocument": "actor.spc",
                      "routes": [{"action": "idle", "facing": "any",
                                  "clip": "idle", "mirrorX": False}]}
            (root / "actor.sproutes").write_text(
                json.dumps(routes), encoding="utf-8")

    def run_variant(self, source_routes=None, variant_routes=None):
        return subprocess.run([
            self.executable,
            str(self.source / "actor.spc"), str(self.source),
            str(source_routes or self.source / "actor.sproutes"), "--variant",
            str(self.variant / "actor.spc"), str(self.variant),
            str(variant_routes or self.variant / "actor.sproutes")],
            capture_output=True, text=True, check=False)

    def test_compatible_variant_checks_both_closures(self):
        result = self.run_variant()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("complete variant compatible", result.stdout)
        self.assertIn("0 once clips, 1 cues, 0 sockets", result.stdout)

    def test_reports_one_shot_authoring_summary(self):
        for root in (self.source, self.variant):
            path = root / "actor.spc"
            document = json.loads(path.read_text(encoding="utf-8"))
            document["clips"][0]["loop"] = False
            path.write_text(json.dumps(document), encoding="utf-8")
        result = self.run_variant()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("1 once clips, 1 cues, 0 sockets", result.stdout)

    def test_rejects_route_difference_and_page_mismatch(self):
        path = self.variant / "actor.sproutes"
        routes = json.loads(path.read_text(encoding="utf-8"))
        routes["routes"][0]["mirrorX"] = True
        path.write_text(json.dumps(routes), encoding="utf-8")
        result = self.run_variant()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("variant action routes differ", result.stderr)
        routes["routes"][0]["mirrorX"] = False
        path.write_text(json.dumps(routes), encoding="utf-8")
        Image.new("RGBA", (3, 4)).save(self.variant / "page.png")
        result = self.run_variant()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("mismatched PNG page", result.stderr)

    def test_rejects_timeline_mismatch(self):
        path = self.variant / "actor.spc"
        document = json.loads(path.read_text(encoding="utf-8"))
        document["clips"][0]["frames"][0]["durationMs"] = 101
        path.write_text(json.dumps(document), encoding="utf-8")
        result = self.run_variant()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("variant art incompatible", result.stderr)

    def test_rejects_truncated_png_after_valid_header(self):
        for root in (self.source, self.variant):
            with self.subTest(root=root.name):
                page = root / "page.png"
                original = page.read_bytes()
                page.write_bytes(original[:24])
                result = self.run_variant()
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("invalid PNG pixel data", result.stderr)
                page.write_bytes(original)

    def test_complete_check_requires_bound_routes_below_each_asset_root(self):
        outside = self.root / "outside.sproutes"
        outside.write_bytes((self.source / "actor.sproutes").read_bytes())
        result = self.run_variant(source_routes=outside)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("route document escapes asset root", result.stderr)

        path = self.variant / "actor.sproutes"
        routes = json.loads(path.read_text(encoding="utf-8"))
        routes["version"] = 1
        del routes["clipDocument"]
        path.write_text(json.dumps(routes), encoding="utf-8")
        result = self.run_variant()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("requires bound routes", result.stderr)


if __name__ == "__main__":
    unittest.main()
