#!/usr/bin/env python3
"""Resolution fixture checks using a small authored clip bundle."""

import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from scale_sprite_clip_fixture import create_fixture
from sprite_clip_workbench import build_payload


class ScaleSpriteClipFixtureTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="ay-sprite-density-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.assets = self.root / "Assets"
        (self.assets / "actor").mkdir(parents=True)
        image = Image.new("RGBA", (2, 2))
        image.putdata([(255, 0, 0, 255), (0, 255, 0, 80),
                       (0, 0, 255, 255), (0, 0, 0, 0)])
        image.save(self.assets / "actor/page.png")
        self.manifest = self.assets / "actor/actor.spc"
        self.document = {
            "format": "AliyatSpriteClips2D", "version": 1,
            "pages": [{"texture": "actor/page.png", "width": 2, "height": 2}],
            "clips": [{"name": "idle", "loop": True, "frames": [{
                "page": 0, "rect": [0, 0, 2, 2], "canvas": [3, 3],
                "trim": [1, 1], "pivot": [1, 2], "durationMs": 120,
                "cues": ["breath"], "sockets": {"hand": [2, 1]}
            }]}]
        }
        self.manifest.write_text(json.dumps(self.document), encoding="utf-8")
        self.routes = self.assets / "actor/actor.sproutes"
        self.routes.write_text(json.dumps({
            "format": "AliyatSpriteClipRoutes2D", "version": 2,
            "clipDocument": "actor/actor.spc",
            "routes": [{"action": "idle", "facing": "any",
                        "clip": "idle", "mirrorX": False}]
        }), encoding="utf-8")
        self.output = self.root / "fixture"

    def create(self, scale=2):
        return create_fixture(self.manifest, self.assets, self.output,
                              "variants/actor2x", "actor", scale, self.routes)

    def test_scales_pixels_geometry_and_routes_but_preserves_timeline(self):
        source_document = self.manifest.read_bytes()
        source_page = (self.assets / "actor/page.png").read_bytes()
        report = self.create()
        self.assertEqual(report["rgba8Bytes"], 64)
        derived = build_payload(self.output / report["document"], self.output)
        frame = derived["document"]["clips"][0]["frames"][0]
        self.assertEqual(frame["rect"], [0, 0, 4, 4])
        self.assertEqual(frame["canvas"], [6, 6])
        self.assertEqual(frame["trim"], [2, 2])
        self.assertEqual(frame["pivot"], [2, 4])
        self.assertEqual(frame["sockets"], {"hand": [4, 2]})
        self.assertEqual(frame["durationMs"], 120)
        self.assertEqual(frame["cues"], ["breath"])
        route = json.loads((self.output / report["routes"]).read_text())
        self.assertEqual(route["clipDocument"], report["document"])
        self.assertEqual(route["routes"][0]["clip"], "idle")
        with Image.open(self.output / "variants/actor2x/actor_00.png") as image:
            self.assertEqual(image.size, (4, 4))
            self.assertEqual(image.getpixel((0, 0)), (255, 0, 0, 255))
            self.assertEqual(image.getpixel((1, 1)), (255, 0, 0, 255))
            self.assertEqual(image.getpixel((2, 0)), (0, 255, 0, 80))
            self.assertEqual(image.getpixel((0, 2)), (0, 0, 255, 255))
        self.assertEqual(self.manifest.read_bytes(), source_document)
        self.assertEqual((self.assets / "actor/page.png").read_bytes(), source_page)
        with self.assertRaisesRegex(ValueError, "already exists"):
            self.create()

    def test_rejects_oversize_before_publishing(self):
        Image.new("RGBA", (3000, 1), (255, 0, 0, 255)).save(
            self.assets / "actor/page.png")
        self.document["pages"][0]["width"] = 3000
        self.document["pages"][0]["height"] = 1
        self.document["clips"][0]["frames"][0]["rect"] = [0, 0, 1, 1]
        self.manifest.write_text(json.dumps(self.document), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "engine dimension"):
            self.create(4)
        self.assertFalse(self.output.exists())

    def test_rejects_unbound_routes_and_unsafe_path(self):
        routes = json.loads(self.routes.read_text())
        routes["clipDocument"] = "actor/other.spc"
        self.routes.write_text(json.dumps(routes), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "bind the source"):
            self.create()
        with self.assertRaisesRegex(ValueError, "Unsafe"):
            create_fixture(self.manifest, self.assets, self.output,
                           "../escape", "actor", 2)
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
