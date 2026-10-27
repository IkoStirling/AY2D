#!/usr/bin/env python3
"""Focused frame-continuity audit checks using a tiny synthetic atlas."""

import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from audit_sprite_clips import audit


class SpriteClipAuditTests(unittest.TestCase):
    def test_reports_visible_baseline_and_repeated_frames(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "textures").mkdir()
            image = Image.new("RGBA", (4, 4), (0, 0, 0, 0))
            image.putpixel((0, 1), (255, 0, 0, 255))
            image.putpixel((2, 0), (0, 255, 0, 255))
            image.save(root / "textures/page.png")
            def frame(x, sockets=None):
                value = {"page": 0, "rect": [x, 0, 2, 2],
                         "canvas": [2, 2], "trim": [0, 0],
                         "pivot": [1, 1], "durationMs": 100}
                if sockets is not None:
                    value["sockets"] = sockets
                return value
            document = {"format": "AliyatSpriteClips2D", "version": 1,
                        "pages": [{"texture": "textures/page.png",
                                   "width": 4, "height": 4}],
                        "clips": [{"name": "idle", "loop": True,
                                   "frames": [frame(0, {"hand": [1, 1]}),
                                              frame(0), frame(2)]}]}
            manifest = root / "actor.spc"
            manifest.write_text(json.dumps(document), encoding="utf-8")
            report = audit(manifest, root)
            self.assertEqual((report["clipCount"], report["frameCount"]), (1, 3))
            clip = report["clips"][0]
            self.assertEqual(clip["visibleBottomRangeFromPivot"], [0, 1])
            self.assertEqual(clip["consecutiveIdenticalFrames"], 1)
            self.assertEqual(clip["frames"][1]["missingSockets"], ["hand"])
            self.assertEqual(clip["frames"][0]["visibleBounds"], [0, 1, 1, 2])
            self.assertEqual(clip["frames"][2]["visibleBounds"], [0, 0, 1, 1])


if __name__ == "__main__":
    unittest.main()
