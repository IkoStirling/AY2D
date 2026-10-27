#!/usr/bin/env python3
"""Focused exact-palette sprite variant publication checks."""

import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from recolor_sprite_clips import create_variant
from sprite_clip_workbench import build_payload


class RecolorSpriteClipsTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="ay-sprite-recolor-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.assets = self.root / "Assets"
        (self.assets / "actor").mkdir(parents=True)
        image = Image.new("RGBA", (2, 2))
        image.putdata([(255, 0, 0, 255), (255, 0, 0, 80),
                       (20, 30, 40, 255), (255, 0, 0, 0)])
        image.save(self.assets / "actor/page.png")
        self.document = {
            "format": "AliyatSpriteClips2D", "version": 1,
            "pages": [{"texture": "actor/page.png", "width": 2, "height": 2}],
            "clips": [{"name": "idle", "loop": True, "frames": [{
                "page": 0, "rect": [0, 0, 2, 2], "canvas": [3, 3],
                "trim": [1, 1], "pivot": [1, 2], "durationMs": 120,
                "cues": ["breathe"], "sockets": {"hand": [2, 1]}
            }]}]
        }
        self.manifest = self.assets / "actor/actor.spc"
        self.manifest.write_text(json.dumps(self.document), encoding="utf-8")
        self.palette = self.root / "palette.json"
        self.palette.write_text(json.dumps({
            "format": "AliyatSpritePaletteSwap2D", "version": 1,
            "colors": [{"from": "#FF0000", "to": "#0066CC"}]
        }), encoding="utf-8")
        self.routes = self.assets / "actor/actor.sproutes"
        self.routes.write_text(json.dumps({
            "format": "AliyatSpriteClipRoutes2D", "version": 2,
            "clipDocument": "actor/actor.spc",
            "routes": [{"action": "idle", "facing": "any",
                        "clip": "idle", "mirrorX": False}]
        }), encoding="utf-8")
        self.output = self.root / "variant"

    def create(self):
        return create_variant(self.manifest, self.assets, self.palette,
                              self.output, "variants/actor_blue", "actor",
                              self.routes)

    def test_publishes_recolor_with_unchanged_animation_geometry_and_alpha(self):
        original_png = (self.assets / "actor/page.png").read_bytes()
        original_document = self.manifest.read_bytes()
        report = self.create()
        self.assertEqual(report["document"], "variants/actor_blue/actor.spc")
        self.assertEqual(report["routes"], "variants/actor_blue/actor.sproutes")
        self.assertEqual(report["replacements"][0]["pixels"], 2)
        derived = build_payload(self.output / report["document"], self.output)
        self.assertEqual(derived["document"]["clips"], self.document["clips"])
        self.assertEqual(derived["document"]["pages"][0]["texture"],
                         "variants/actor_blue/actor_00.png")
        bound = json.loads((self.output / report["routes"]).read_text(encoding="utf-8"))
        self.assertEqual(bound["clipDocument"], report["document"])
        self.assertEqual(bound["routes"], json.loads(
            self.routes.read_text(encoding="utf-8"))["routes"])
        with Image.open(self.output / "variants/actor_blue/actor_00.png") as image:
            self.assertEqual(image.tobytes(), bytes([
                0, 102, 204, 255, 0, 102, 204, 80,
                20, 30, 40, 255, 0, 102, 204, 0]))
        self.assertEqual((self.assets / "actor/page.png").read_bytes(), original_png)
        self.assertEqual(self.manifest.read_bytes(), original_document)
        with self.assertRaisesRegex(ValueError, "already exists"):
            self.create()

    def test_invalid_palette_and_no_visible_match_publish_nothing(self):
        value = json.loads(self.palette.read_text(encoding="utf-8"))
        value["colors"].append({"from": "#ff0000", "to": "#FFFFFF"})
        self.palette.write_text(json.dumps(value), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            self.create()
        self.assertFalse(self.output.exists())
        value["colors"] = [{"from": "#ABCDEF", "to": "#FFFFFF"}]
        self.palette.write_text(json.dumps(value), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "No palette source"):
            self.create()
        self.assertFalse(self.output.exists())

    def test_rejects_unsafe_logical_prefix(self):
        with self.assertRaisesRegex(ValueError, "Unsafe"):
            create_variant(self.manifest, self.assets, self.palette,
                           self.output, "../actor", "actor")
        self.assertFalse(self.output.exists())

    def test_rejects_routes_bound_to_a_different_document(self):
        value = json.loads(self.routes.read_text(encoding="utf-8"))
        value["clipDocument"] = "actor/other.spc"
        self.routes.write_text(json.dumps(value), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "bind the source"):
            self.create()
        self.assertFalse(self.output.exists())

    def test_rejects_derived_atlas_path_over_engine_limit(self):
        long_prefix = "/".join(["a" * 64] * 8)
        with self.assertRaisesRegex(ValueError, "format bounds"):
            create_variant(self.manifest, self.assets, self.palette,
                           self.output, long_prefix, "actor")
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
