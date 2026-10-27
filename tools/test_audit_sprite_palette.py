#!/usr/bin/env python3
"""Palette audit counts frame interiors and exact recolor coverage."""

import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from audit_sprite_palette import audit_palette


class AuditSpritePaletteTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="ay-sprite-palette-audit-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.assets = self.root / "Assets"
        self.assets.mkdir()
        image = Image.new("RGBA", (3, 2))
        image.putdata([(255, 0, 0, 255), (255, 0, 0, 0), (0, 255, 0, 255),
                       (0, 0, 255, 255), (0, 0, 255, 255), (0, 255, 0, 255)])
        image.save(self.assets / "page.png")
        frame = {"page": 0, "rect": [0, 0, 2, 2], "canvas": [2, 2],
                 "trim": [0, 0], "pivot": [1, 1], "durationMs": 100}
        self.document = self.assets / "actor.spc"
        self.document.write_text(json.dumps({
            "format": "AliyatSpriteClips2D", "version": 1,
            "pages": [{"texture": "page.png", "width": 3, "height": 2}],
            "clips": [{"name": "idle", "loop": True, "frames": [frame]},
                      {"name": "move", "loop": True, "frames": [frame]}]
        }), encoding="utf-8")
        self.palette = self.root / "palette.json"
        self.palette.write_text(json.dumps({
            "format": "AliyatSpritePaletteSwap2D", "version": 1,
            "colors": [{"from": "#0000FF", "to": "#6600FF"},
                       {"from": "#00FF00", "to": "#FFFFFF"}]
        }), encoding="utf-8")

    def test_excludes_gutter_transparency_and_reports_clip_coverage(self):
        result = audit_palette(self.document, self.assets, 8, self.palette)
        self.assertEqual(result["frames"], 2)
        self.assertEqual(result["sampledPixels"], 8)
        self.assertEqual(result["visiblePixelSamples"], 6)
        self.assertEqual(result["distinctRgbColors"], 2)
        self.assertEqual(result["topColors"][0]["rgb"], "#0000FF")
        self.assertEqual(result["topColors"][0]["visibleSamples"], 4)
        self.assertEqual(result["topColors"][0]["clipCount"], 2)
        self.assertEqual(result["mappedVisibleSamples"], 4)
        self.assertEqual(result["mappedVisibleFraction"], 0.666667)
        self.assertEqual(result["unmatchedMappings"], ["#00FF00"])

    def test_rejects_unbounded_top_count(self):
        with self.assertRaisesRegex(ValueError, "1..256"):
            audit_palette(self.document, self.assets, 0)


if __name__ == "__main__":
    unittest.main()
