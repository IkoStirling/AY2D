#!/usr/bin/env python3
"""Focused uniform-redraw atlas and viewport planning checks."""

import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from plan_sprite_density import pack_dimensions, plan


class SpriteDensityPlanTests(unittest.TestCase):
    def test_shelf_pages_expand_with_uniform_density(self):
        frames = [{"canvas": [250, 250], "rect": [0, 0, 250, 250]}] * 4
        low = pack_dimensions(frames, 1, 512)
        high = pack_dimensions(frames, 2, 512)
        self.assertEqual(low["pageDimensions"], [[508, 508]])
        self.assertEqual(high["pageDimensions"], [[504, 504]] * 4)
        self.assertEqual((low["pageCount"], high["pageCount"]), (1, 4))
        self.assertEqual(high["trimmedPixels"], 4 * low["trimmedPixels"])
        with self.assertRaisesRegex(ValueError, "frame exceeds"):
            pack_dimensions(frames, 3, 512)

    def test_screen_footprint_and_input_refusals(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            assets = root / "Assets"
            (assets / "textures").mkdir(parents=True)
            Image.new("RGBA", (4, 4), (255, 255, 255, 255)).save(
                assets / "textures/page.png")
            document = {
                "format": "AliyatSpriteClips2D", "version": 1,
                "pages": [{"texture": "textures/page.png",
                           "width": 4, "height": 4}],
                "clips": [{"name": "idle", "loop": True, "frames": [{
                    "page": 0, "rect": [0, 0, 4, 4],
                    "canvas": [4, 4], "trim": [0, 0],
                    "pivot": [2, 3], "durationMs": 100}]}]}
            manifest = assets / "actor.spc"
            manifest.write_text(json.dumps(document), encoding="utf-8")
            result = plan(manifest, assets, [1, 2], 512,
                          actor_world_height=4, visible_world_height=8,
                          viewport_heights=[8, 16], reference_clip="idle")
            self.assertEqual(result["actualPageDimensions"], [[4, 4]])
            self.assertEqual(result["scenarios"][0]["pageDimensions"], [[8, 8]])
            self.assertEqual(result["scenarios"][0]["screenFootprints"][0][
                "screenPixelsPerArtPixel"], 1.0)
            self.assertTrue(result["scenarios"][1]["screenFootprints"][0][
                "minified"])
            with self.assertRaisesRegex(ValueError, "Unknown reference"):
                plan(manifest, assets, [1], 512, reference_clip="missing")
            with self.assertRaisesRegex(ValueError, "requires"):
                plan(manifest, assets, [1], 512, viewport_heights=[720])
            with self.assertRaisesRegex(ValueError, "unique scales"):
                plan(manifest, assets, [1, 1], 512)


if __name__ == "__main__":
    unittest.main()
