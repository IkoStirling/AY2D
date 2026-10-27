from __future__ import annotations

import io
import json
import tempfile
import unittest
import zipfile
from pathlib import Path

from PIL import Image

from import_sprite_clips import import_clips
from preview_sprite_clips import render_clip


def png() -> bytes:
    image = Image.new("RGBA", (8, 8), (0, 0, 0, 0))
    image.putpixel((2, 3), (255, 0, 0, 255))
    image.putpixel((5, 6), (255, 0, 0, 255))
    stream = io.BytesIO()
    image.save(stream, format="PNG")
    return stream.getvalue()


class ImportSpriteClipsTests(unittest.TestCase):
    def make_zip(self, path: Path, frame_name: str):
        metadata = {"states": [{"folder": "actor", "frames": {
            "animations": {"idle": {"south": [frame_name]}},
            "rotations": {}}}]}
        with zipfile.ZipFile(path, "w") as archive:
            archive.writestr("metadata.json", json.dumps(metadata))
            archive.writestr(frame_name, png())

    def test_trimmed_frame_retains_logical_canvas_and_pivot(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            archive = root / "actor.zip"
            self.make_zip(archive, "actor/idle/south/000.png")
            output = root / "output"
            result = import_clips([archive], output, "textures/actor", "actor",
                                  83, set(), False, set())
            frame = result["clips"][0]["frames"][0]
            self.assertEqual(frame["canvas"], [8, 8])
            self.assertEqual(frame["trim"], [2, 3])
            self.assertEqual(frame["rect"][2:], [4, 4])
            self.assertEqual(frame["pivot"], [4, 7])
            self.assertEqual(frame["durationMs"], 83)
            self.assertEqual(result["pages"][0]["texture"],
                             "textures/actor/actor_page_000.png")
            self.assertTrue((output / "actor_page_000.png").exists())
            self.assertTrue((output / "actor.spc").exists())
            with self.assertRaises(ValueError):
                import_clips([archive], output, "textures/actor", "actor",
                             83, set(), False, set())

    def test_larger_page_accepts_high_resolution_frame_without_changing_default(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            archive = root / "wide.zip"
            name = "actor/idle/south/000.png"
            metadata = {"states": [{"folder": "actor", "frames": {
                "animations": {"idle": {"south": [name]}}, "rotations": {}}}]}
            payload = io.BytesIO()
            Image.new("RGBA", (2050, 4), (255, 0, 0, 255)).save(
                payload, format="PNG")
            with zipfile.ZipFile(archive, "w") as writer:
                writer.writestr("metadata.json", json.dumps(metadata))
                writer.writestr(name, payload.getvalue())
            output = root / "output"
            with self.assertRaisesRegex(ValueError, "exceeds atlas page"):
                import_clips([archive], output, "textures/actor", "actor",
                             100, set(), False, set())
            self.assertFalse(output.exists())
            with self.assertRaisesRegex(ValueError, "Atlas size"):
                import_clips([archive], output, "textures/actor", "actor",
                             100, set(), False, set(), atlas_size=3000)
            result = import_clips([archive], output, "textures/actor", "actor",
                                  100, set(), False, set(), atlas_size=4096)
            self.assertEqual(result["clips"][0]["frames"][0]["rect"][2], 2050)
            self.assertEqual(result["pages"][0]["width"], 2054)

    def test_png_frame_directory_matches_zip_and_rejects_traversal(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            name = "actor/idle/south/000.png"
            archive = root / "actor.zip"
            self.make_zip(archive, name)
            source = root / "frames"
            (source / "actor/idle/south").mkdir(parents=True)
            with zipfile.ZipFile(archive) as reader:
                (source / "metadata.json").write_bytes(
                    reader.read("metadata.json"))
                (source / name).write_bytes(reader.read(name))
            zipped = root / "zip-output"
            directory = root / "directory-output"
            import_clips([archive], zipped, "textures/actor", "actor",
                         83, set(), False, set())
            import_clips([source], directory, "textures/actor", "actor",
                         83, set(), False, set())
            self.assertEqual((zipped / "actor.spc").read_bytes(),
                             (directory / "actor.spc").read_bytes())
            self.assertEqual((zipped / "actor_page_000.png").read_bytes(),
                             (directory / "actor_page_000.png").read_bytes())
            metadata = json.loads((source / "metadata.json").read_text())
            metadata["states"][0]["frames"]["animations"]["idle"]["south"] = [
                "../outside.png"]
            (source / "metadata.json").write_text(json.dumps(metadata))
            bad_output = root / "bad-output"
            with self.assertRaisesRegex(ValueError, "Unsafe frame path"):
                import_clips([source], bad_output, "textures/actor", "actor",
                             83, set(), False, set())
            self.assertFalse(bad_output.exists())
            metadata["states"][0]["frames"]["animations"]["idle"]["south"] = [
                "actor/idle/south/missing.png"]
            (source / "metadata.json").write_text(json.dumps(metadata))
            with self.assertRaisesRegex(ValueError, "Missing frame"):
                import_clips([source], bad_output, "textures/actor", "actor",
                             83, set(), False, set())
            self.assertFalse(bad_output.exists())

    def test_visible_bottom_pivot_is_shared_across_clip_and_annotations_win(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            archive = root / "actor.zip"
            first = "actor/idle/south/000.png"
            second = "actor/idle/south/001.png"
            metadata = {"states": [{"folder": "actor", "frames": {
                "animations": {"idle": {"south": [first, second]}},
                "rotations": {}}}]}
            high = Image.new("RGBA", (8, 8), (0, 0, 0, 0))
            high.putpixel((3, 2), (255, 0, 0, 255))
            payload = io.BytesIO()
            high.save(payload, format="PNG")
            with zipfile.ZipFile(archive, "w") as writer:
                writer.writestr("metadata.json", json.dumps(metadata))
                writer.writestr(first, png())
                writer.writestr(second, payload.getvalue())
            annotations = root / "annotations.json"
            annotations.write_text(json.dumps({
                "format": "AliyatSpriteClipAnnotations2D", "version": 1,
                "clips": {"actor/idle/south": {"frames": {
                    "1": {"pivot": [4, 5]}}}}}))
            result = import_clips([archive], root / "out", "textures/actor",
                                  "actor", 100, set(), False, set(),
                                  annotations, pivot_visible_bottom=True)
            frames = result["clips"][0]["frames"]
            self.assertEqual(frames[0]["pivot"], [4, 6])
            self.assertEqual(frames[1]["pivot"], [4, 5])
            mixed = root / "mixed.zip"
            taller = io.BytesIO()
            Image.new("RGBA", (8, 9), (255, 0, 0, 255)).save(
                taller, format="PNG")
            with zipfile.ZipFile(mixed, "w") as writer:
                writer.writestr("metadata.json", json.dumps(metadata))
                writer.writestr(first, png())
                writer.writestr(second, taller.getvalue())
            rejected = root / "rejected"
            with self.assertRaisesRegex(ValueError, "one canvas height"):
                import_clips([mixed], rejected, "textures/actor", "actor",
                             100, set(), False, set(),
                             pivot_visible_bottom=True)
            self.assertFalse(rejected.exists())

    def test_retarget_scales_positions_and_preserves_timing_and_cues(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            name = "actor/idle/south/000.png"
            old_zip = root / "old.zip"
            self.make_zip(old_zip, name)
            annotations = root / "old-annotations.json"
            annotations.write_text(json.dumps({
                "format": "AliyatSpriteClipAnnotations2D", "version": 1,
                "clips": {"actor/idle/south": {"loop": False, "frames": {
                    "0": {"durationMs": 250, "pivot": [3, 6],
                          "cues": ["blink"], "sockets": {"hand": [5, 4]}}}}}}))
            old_output = root / "old-output"
            import_clips([old_zip], old_output, "textures/actor", "actor",
                         100, set(), False, set(), annotations)
            new_zip = root / "new.zip"
            metadata = {"states": [{"folder": "actor", "frames": {
                "animations": {"idle": {"south": [name]}},
                "rotations": {}}}]}
            payload = io.BytesIO()
            Image.new("RGBA", (16, 16), (255, 0, 0, 255)).save(
                payload, format="PNG")
            with zipfile.ZipFile(new_zip, "w") as writer:
                writer.writestr("metadata.json", json.dumps(metadata))
                writer.writestr(name, payload.getvalue())
            result = import_clips([new_zip], root / "new-output",
                                  "textures/actor", "actor", 100, set(),
                                  False, set(), retarget_from=old_output / "actor.spc")
            clip = result["clips"][0]
            frame = clip["frames"][0]
            self.assertFalse(clip["loop"])
            self.assertEqual(frame["durationMs"], 250)
            self.assertEqual(frame["pivot"], [6, 12])
            self.assertEqual(frame["cues"], ["blink"])
            self.assertEqual(frame["sockets"], {"hand": [10, 8]})
            rejected = root / "rejected"
            with self.assertRaisesRegex(ValueError, "omit --once"):
                import_clips([new_zip], rejected, "textures/actor", "actor",
                             100, set(), False, {"actor/idle/south"},
                             retarget_from=old_output / "actor.spc")
            self.assertFalse(rejected.exists())
            mismatch = root / "mismatch.spc"
            old_document = json.loads((old_output / "actor.spc").read_text())
            old_document["clips"][0]["frames"].append(
                old_document["clips"][0]["frames"][0])
            mismatch.write_text(json.dumps(old_document))
            with self.assertRaisesRegex(ValueError, "frame count mismatch"):
                import_clips([new_zip], rejected, "textures/actor", "actor",
                             100, set(), False, set(), retarget_from=mismatch)
            self.assertFalse(rejected.exists())

    def test_path_traversal_rejected_without_publishing(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            archive = root / "bad.zip"
            self.make_zip(archive, "../bad.png")
            output = root / "output"
            with self.assertRaises(ValueError):
                import_clips([archive], output, "textures/actor", "actor",
                             100, set(), False, set())
            self.assertFalse(output.exists())

    def test_annotations_preserve_authored_timing_and_attachment(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            archive = root / "actor.zip"
            self.make_zip(archive, "actor/idle/south/000.png")
            annotations = root / "authoring.json"
            annotations.write_text(json.dumps({
                "format": "AliyatSpriteClipAnnotations2D", "version": 1,
                "clips": {"actor/idle/south": {"loop": False, "frames": {
                    "0": {"durationMs": 250, "pivot": [3, 7],
                          "cues": ["blink"], "sockets": {"hand": [5, 4]}}}}}
            }), encoding="utf-8")
            output = root / "output"
            result = import_clips([archive], output, "textures/actor", "actor",
                                  100, set(), False, set(), annotations)
            clip = result["clips"][0]
            self.assertFalse(clip["loop"])
            self.assertEqual(clip["frames"][0]["durationMs"], 250)
            self.assertEqual(clip["frames"][0]["pivot"], [3, 7])
            self.assertEqual(clip["frames"][0]["cues"], ["blink"])
            self.assertEqual(clip["frames"][0]["sockets"], {"hand": [5, 4]})

    def test_invalid_annotations_do_not_publish_assets(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            archive = root / "actor.zip"
            self.make_zip(archive, "actor/idle/south/000.png")
            annotations = root / "authoring.json"
            annotations.write_text(json.dumps({
                "format": "AliyatSpriteClipAnnotations2D", "version": 1,
                "clips": {"actor/idle/south": {"frames": {
                    "1": {"durationMs": 0}}}}
            }), encoding="utf-8")
            output = root / "output"
            with self.assertRaises(ValueError):
                import_clips([archive], output, "textures/actor", "actor",
                             100, set(), False, set(), annotations)
            self.assertFalse(output.exists())

    def test_preview_restores_trimmed_pixels_on_logical_canvas(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            archive = root / "actor.zip"
            self.make_zip(archive, "actor/idle/south/000.png")
            imported = root / "Assets" / "textures" / "actor"
            import_clips([archive], imported, "textures/actor", "actor",
                         83, set(), False, set())
            preview = root / "preview.png"
            count, size = render_clip(imported / "actor.spc", root / "Assets",
                                      "actor/idle/south", preview)
            self.assertEqual((count, size), (1, (8, 8)))
            with Image.open(preview) as image:
                self.assertEqual(image.getpixel((2, 3)), (255, 0, 0, 255))
                self.assertEqual(image.getpixel((0, 0)), (0, 0, 0, 0))
            with self.assertRaises(ValueError):
                render_clip(imported / "actor.spc", root / "Assets",
                            "actor/idle/south", preview)


if __name__ == "__main__":
    unittest.main()
