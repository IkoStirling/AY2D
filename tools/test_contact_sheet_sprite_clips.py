#!/usr/bin/env python3
"""Contact sheet generation keeps source art and aligns frame pivots."""

import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from contact_sheet_sprite_clips import (make_clip_timeline, make_contact_sheet,
                                        selected_indices)


class ContactSheetSpriteClipsTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="ay-sprite-contact-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.assets = self.root / "Assets"
        self.assets.mkdir()
        page = Image.new("RGBA", (2, 1), (255, 0, 0, 255))
        page.save(self.assets / "page.png")
        frame = {"page": 0, "rect": [0, 0, 2, 1],
                 "canvas": [4, 3], "trim": [1, 1], "pivot": [2, 2],
                 "durationMs": 100}
        self.document = self.assets / "actor.spc"
        self.document.write_text(json.dumps({
            "format": "AliyatSpriteClips2D", "version": 1,
            "pages": [{"texture": "page.png", "width": 2, "height": 1}],
            "clips": [{"name": "idle", "loop": True,
                       "frames": [frame, frame, frame, frame]}]
        }), encoding="utf-8")

    def test_selects_first_middle_last_and_keeps_source(self):
        original = (self.assets / "page.png").read_bytes()
        self.assertEqual(selected_indices(4), [0, 1, 3])
        self.assertEqual(selected_indices(1), [0])
        sheet = make_contact_sheet(self.document, self.assets, 1, 2)
        self.assertGreater(sheet.width, 70)
        self.assertGreater(sheet.height, 50)
        self.assertIn((255, 0, 0, 255), set(sheet.get_flattened_data()))
        self.assertEqual((self.assets / "page.png").read_bytes(), original)

    def test_rejects_invalid_layout(self):
        with self.assertRaisesRegex(ValueError, "Columns"):
            make_contact_sheet(self.document, self.assets, 9, 1)

    def test_full_timeline_shows_every_frame_without_changing_atlas(self):
        original = (self.assets / "page.png").read_bytes()
        sheet = make_clip_timeline(self.document, self.assets, "idle", 2, 2)
        self.assertGreater(sheet.height, 70)
        self.assertIn((255, 0, 0, 255), set(sheet.get_flattened_data()))
        self.assertEqual((self.assets / "page.png").read_bytes(), original)
        with self.assertRaisesRegex(ValueError, "Unknown clip"):
            make_clip_timeline(self.document, self.assets, "missing")


if __name__ == "__main__":
    unittest.main()
