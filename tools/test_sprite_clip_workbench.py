#!/usr/bin/env python3
"""Focused safety and authoring-output checks for the offline workbench."""

import base64
import json
import re
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from sprite_clip_workbench import build_payload, write_workbench


class WorkbenchTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="ay-sprite-workbench-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.assets = self.root / "Assets"
        (self.assets / "textures").mkdir(parents=True)
        Image.new("RGBA", (4, 4), (30, 150, 220, 255)).save(
            self.assets / "textures/actor.png")
        self.document = {
            "format": "AliyatSpriteClips2D", "version": 1,
            "pages": [{"texture": "textures/actor.png", "width": 4, "height": 4}],
            "clips": [{"name": "idle/south", "loop": True, "frames": [{
                "page": 0, "rect": [0, 0, 4, 4], "canvas": [6, 6],
                "trim": [1, 1], "pivot": [3, 5], "durationMs": 120
            }]}]
        }
        self.manifest = self.root / "actor.spc"
        self.write_manifest()

    def write_manifest(self):
        self.manifest.write_text(
            json.dumps(self.document, ensure_ascii=False), encoding="utf-8")

    def test_embeds_validated_art_without_changing_sources(self):
        original = self.manifest.read_bytes()
        output = self.root / "review.html"
        result = write_workbench(self.manifest, self.assets, output)
        self.assertEqual(self.manifest.read_bytes(), original)
        self.assertEqual(len(result["images"]), 1)
        html = output.read_text(encoding="utf-8")
        encoded = re.search(
            r'<script id="payload" type="text/plain">([^<]+)</script>',
            html).group(1)
        embedded = json.loads(base64.b64decode(encoded))
        self.assertEqual(embedded["document"]["clips"][0]["name"], "idle/south")
        self.assertTrue(embedded["images"][0].startswith("data:image/png;base64,"))
        self.assertEqual(embedded["clipDocument"], "")
        self.assertIn("AliyatSpriteClipAnnotations2D", html)
        self.assertIn('id="routeExport"', html)
        self.assertIn('id="routeImport"', html)
        self.assertIn('id="routeCoverage"', html)
        self.assertIn('id="unboundClips"', html)
        self.assertIn('if(previewMirror){ctx.translate(canvas.width,0);ctx.scale(-1,1)}', html)
        with self.assertRaisesRegex(ValueError, "already exists"):
            write_workbench(self.manifest, self.assets, output)

    def test_embeds_asset_relative_clip_path_for_bound_route_export(self):
        manifest = self.assets / "actors/hero.spc"
        manifest.parent.mkdir()
        manifest.write_text(json.dumps(self.document), encoding="utf-8")
        payload = build_payload(manifest, self.assets)
        self.assertEqual(payload["clipDocument"], "actors/hero.spc")

    def test_rejects_missing_corrupt_mismatched_and_escaping_pages(self):
        page = self.document["pages"][0]
        page["width"] = 5
        self.write_manifest()
        with self.assertRaisesRegex(ValueError, "dimensions"):
            build_payload(self.manifest, self.assets)
        page["width"] = 4
        page["texture"] = "../outside.png"
        self.write_manifest()
        with self.assertRaisesRegex(ValueError, "path"):
            build_payload(self.manifest, self.assets)
        page["texture"] = "textures/actor.png"
        self.write_manifest()
        (self.assets / "textures/actor.png").write_bytes(b"not a PNG")
        with self.assertRaises((ValueError, OSError)):
            build_payload(self.manifest, self.assets)

    def test_rejects_invalid_frame_before_creating_output(self):
        self.document["clips"][0]["frames"][0]["rect"] = [2, 2, 4, 4]
        self.write_manifest()
        output = self.root / "review.html"
        with self.assertRaisesRegex(ValueError, "geometry"):
            write_workbench(self.manifest, self.assets, output)
        self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
