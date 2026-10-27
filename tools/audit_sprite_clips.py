#!/usr/bin/env python3
"""Measure authored sprite clip continuity without guessing gameplay semantics.

Requires Pillow. Reads a validated .spc and PNG closure, writes a JSON report
to a new path (or stdout), and never modifies source art. Pixel coordinates
remain in each frame's logical canvas so differing trim rectangles are
comparable. Baseline drift is descriptive: jumps and poses may be intentional.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image

from sprite_clip_workbench import build_payload

MAX_COMPARISON_PIXELS = 16 * 1024 * 1024


def compare_visible_frames(first: tuple[Image.Image, dict],
                           second: tuple[Image.Image, dict]) -> dict:
    """Compare two authored frames at their shared pivot, ignoring hidden RGB."""
    inputs = (first, second)
    left = min(frame["trim"][0] - frame["pivot"][0]
               for _, frame in inputs)
    top = min(frame["trim"][1] - frame["pivot"][1]
              for _, frame in inputs)
    right = max(frame["trim"][0] - frame["pivot"][0] + patch.width
                for patch, frame in inputs)
    bottom = max(frame["trim"][1] - frame["pivot"][1] + patch.height
                 for patch, frame in inputs)
    width, height = right - left, bottom - top
    if width * height > MAX_COMPARISON_PIXELS:
        return {"measured": False, "reason": "comparisonCanvasTooLarge"}
    canvases = []
    for patch, frame in inputs:
        canvas = Image.new("RGBA", (width, height))
        canvas.paste(patch, (frame["trim"][0] - frame["pivot"][0] - left,
                             frame["trim"][1] - frame["pivot"][1] - top))
        canvases.append(canvas)
    visible_union = changed = 0
    for a, b in zip(canvases[0].get_flattened_data(),
                    canvases[1].get_flattened_data()):
        if not (a[3] or b[3]):
            continue
        visible_union += 1
        changed += ((a if a[3] else (0, 0, 0, 0)) !=
                    (b if b[3] else (0, 0, 0, 0)))
    return {"measured": True, "changedVisiblePixels": changed,
            "unionVisiblePixels": visible_union,
            "changedFraction": changed / visible_union if visible_union else 0.0}


def audit(manifest: Path, asset_root: Path) -> dict:
    document = build_payload(manifest, asset_root)["document"]
    root = asset_root.resolve(strict=True)
    atlas = []
    for page in document["pages"]:
        with Image.open(root / page["texture"]) as opened:
            atlas.append(opened.convert("RGBA"))
    result = {
        "format": "AliyatSpriteClipAudit2D",
        "version": 1,
        "source": manifest.name,
        "pageCount": len(atlas),
        "clipCount": len(document["clips"]),
        "frameCount": sum(len(clip["frames"]) for clip in document["clips"]),
        "clips": [],
    }
    for clip in document["clips"]:
        frames = []
        frame_images = []
        prior_fingerprint = None
        repeated = 0
        all_sockets = set()
        for frame in clip["frames"]:
            all_sockets.update(frame.get("sockets", {}))
        for index, frame in enumerate(clip["frames"]):
            x, y, width, height = frame["rect"]
            trim_x, trim_y = frame["trim"]
            pivot_x, pivot_y = frame["pivot"]
            patch = atlas[frame["page"]].crop((x, y, x + width, y + height))
            frame_images.append((patch, frame))
            alpha = patch.getchannel("A")
            box = alpha.getbbox()
            visible = 0 if box is None else sum(alpha.histogram()[1:])
            if box is None:
                bounds = None
                bottom = None
            else:
                bounds = [trim_x + box[0], trim_y + box[1],
                          trim_x + box[2], trim_y + box[3]]
                bottom = bounds[3] - pivot_y
            fingerprint = hashlib.sha256(
                patch.tobytes() +
                json.dumps([frame["canvas"], frame["trim"], frame["pivot"]],
                           separators=(",", ":")).encode("ascii")
            ).hexdigest()
            same_as_previous = prior_fingerprint == fingerprint
            repeated += same_as_previous
            prior_fingerprint = fingerprint
            frames.append({
                "index": index,
                "canvas": frame["canvas"],
                "durationMs": frame["durationMs"],
                "visibleBounds": bounds,
                "visiblePixels": visible,
                "visibleBottomFromPivot": bottom,
                "sameAsPrevious": same_as_previous,
                "missingSockets": sorted(all_sockets - set(frame.get("sockets", {}))),
            })
        bottoms = [frame["visibleBottomFromPivot"] for frame in frames
                   if frame["visibleBottomFromPivot"] is not None]
        adjacent_changes = [compare_visible_frames(a, b) for a, b in
                            zip(frame_images, frame_images[1:])]
        loop_change = (compare_visible_frames(frame_images[-1], frame_images[0])
                       if clip["loop"] and len(frame_images) > 1 else None)
        result["clips"].append({
            "name": clip["name"],
            "loop": clip["loop"],
            "frameCount": len(frames),
            "totalDurationMs": sum(frame["durationMs"] for frame in frames),
            "canvasSizes": sorted({tuple(frame["canvas"]) for frame in frames}),
            "emptyFrames": [frame["index"] for frame in frames
                            if frame["visibleBounds"] is None],
            "consecutiveIdenticalFrames": repeated,
            "visibleBottomRangeFromPivot":
                [min(bottoms), max(bottoms)] if bottoms else None,
            "socketNames": sorted(all_sockets),
            "adjacentVisibleChanges": adjacent_changes,
            "loopSeamVisibleChange": loop_change,
            "frames": frames,
        })
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--output", type=Path,
                        help="new JSON path; omitted writes to stdout")
    args = parser.parse_args()
    report = audit(args.manifest, args.asset_root)
    data = json.dumps(report, ensure_ascii=False, indent=2) + "\n"
    if args.output:
        with args.output.open("x", encoding="utf-8", newline="\n") as target:
            target.write(data)
    else:
        print(data, end="")


if __name__ == "__main__":
    main()
