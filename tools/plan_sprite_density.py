#!/usr/bin/env python3
"""Estimate atlas and screen footprint for uniform integer-density redraws.

This is a planning model, not a generated high-resolution texture. It assumes
each frame keeps its order and logical silhouette with every trimmed width,
height and canvas dimension multiplied by the selected scale. New art may
change trims, compression and visual readability; rerun the importer and
inspect the real pages before publishing. Source assets are never changed.
"""

from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

from import_sprite_clips import ALLOWED_ATLAS_SIZES, PADDING
from sprite_clip_workbench import build_payload


def pack_dimensions(frames: list[dict], scale: int, atlas_size: int) -> dict:
    if type(scale) is not int or not 1 <= scale <= 8:
        raise ValueError("Uniform scale must be an integer from 1 to 8")
    if atlas_size not in ALLOWED_ATLAS_SIZES:
        raise ValueError("Atlas size must be 512, 1024, 2048 or 4096")
    pages: list[list[int]] = []
    cursor_x = cursor_y = row_height = used_x = used_y = 0
    trimmed_pixels = padded_pixels = 0

    def flush() -> None:
        nonlocal cursor_x, cursor_y, row_height, used_x, used_y
        if not used_x:
            return
        pages.append([used_x, used_y])
        if len(pages) > 64:
            raise ValueError("Predicted atlas exceeds 64 pages")
        cursor_x = cursor_y = row_height = used_x = used_y = 0

    for frame in frames:
        canvas_w, canvas_h = frame["canvas"]
        width, height = frame["rect"][2:]
        if canvas_w * scale > 8192 or canvas_h * scale > 8192:
            raise ValueError("Predicted canvas exceeds 8192 pixels")
        width *= scale
        height *= scale
        padded_w = width + 2 * PADDING
        padded_h = height + 2 * PADDING
        if padded_w > atlas_size or padded_h > atlas_size:
            raise ValueError("Predicted frame exceeds atlas page")
        if cursor_x + padded_w > atlas_size:
            cursor_y += row_height
            cursor_x = row_height = 0
        if cursor_y + padded_h > atlas_size:
            flush()
        cursor_x += padded_w
        row_height = max(row_height, padded_h)
        used_x = max(used_x, cursor_x)
        used_y = max(used_y, cursor_y + row_height)
        trimmed_pixels += width * height
        padded_pixels += padded_w * padded_h
    flush()
    cropped_pixels = sum(width * height for width, height in pages)
    return {
        "scale": scale,
        "pageCount": len(pages),
        "pageDimensions": pages,
        "trimmedPixels": trimmed_pixels,
        "paddedPixels": padded_pixels,
        "croppedAtlasPixels": cropped_pixels,
        "rgba8Bytes": cropped_pixels * 4,
        "occupiedRatioOfCroppedAtlas": round(padded_pixels / cropped_pixels, 6),
    }


def plan(manifest: Path, asset_root: Path, scales: list[int], atlas_size: int,
         actor_world_height: float | None = None,
         visible_world_height: float | None = None,
         viewport_heights: list[int] | None = None,
         reference_clip: str | None = None) -> dict:
    payload = build_payload(manifest, asset_root)
    document = payload["document"]
    clips = document["clips"]
    reference = next((clip for clip in clips if clip["name"] == reference_clip),
                     None) if reference_clip else clips[0]
    if reference is None:
        raise ValueError("Unknown reference clip")
    reference_height = reference["frames"][0]["canvas"][1]
    if len(scales) != len(set(scales)) or not scales or len(scales) > 8:
        raise ValueError("Supply 1..8 unique scales")
    if viewport_heights is None:
        viewport_heights = []
    if len(viewport_heights) > 8 or len(viewport_heights) != len(set(viewport_heights)):
        raise ValueError("Supply at most 8 unique viewport heights")
    has_screen = (actor_world_height is not None or
                  visible_world_height is not None or viewport_heights)
    if has_screen and (actor_world_height is None or
                       visible_world_height is None or not viewport_heights):
        raise ValueError("Screen estimate requires actor, visible and viewport heights")
    if has_screen and (not math.isfinite(actor_world_height) or
                       not math.isfinite(visible_world_height) or
                       actor_world_height <= 0 or visible_world_height <= 0 or
                       any(type(height) is not int or not 1 <= height <= 16384
                           for height in viewport_heights)):
        raise ValueError("Invalid screen estimate dimensions")
    frames = [frame for clip in clips for frame in clip["frames"]]
    scenarios = []
    for scale in scales:
        scenario = pack_dimensions(frames, scale, atlas_size)
        if has_screen:
            scenario["screenFootprints"] = [
                {"viewportHeightPx": viewport,
                 "screenPixelsPerArtPixel": round(
                     actor_world_height * viewport /
                     (visible_world_height * reference_height * scale), 6),
                 "minified": actor_world_height * viewport <
                     visible_world_height * reference_height * scale}
                for viewport in viewport_heights]
        scenarios.append(scenario)
    return {
        "format": "AliyatSpriteDensityPlan2D",
        "version": 1,
        "source": manifest.name,
        "clipCount": len(clips),
        "frameCount": len(frames),
        "referenceClip": reference["name"],
        "referenceCanvasHeight": reference_height,
        "atlasSize": atlas_size,
        "actualPageDimensions": [[page["width"], page["height"]]
                                 for page in document["pages"]],
        "assumption": "Uniform integer redraw with unchanged trim proportions and frame order; RGBA8 base level only",
        "scenarios": scenarios,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--atlas-size", type=int, default=2048)
    parser.add_argument("--scales", type=int, nargs="+", default=[1, 2, 3])
    parser.add_argument("--reference-clip")
    parser.add_argument("--actor-world-height", type=float)
    parser.add_argument("--visible-world-height", type=float)
    parser.add_argument("--viewport-heights", type=int, nargs="+")
    parser.add_argument("--output", type=Path,
                        help="new JSON path; omitted writes to stdout")
    args = parser.parse_args()
    result = plan(args.manifest, args.asset_root, args.scales, args.atlas_size,
                  args.actor_world_height, args.visible_world_height,
                  args.viewport_heights, args.reference_clip)
    data = json.dumps(result, ensure_ascii=False, indent=2) + "\n"
    if args.output:
        with args.output.open("x", encoding="utf-8", newline="\n") as target:
            target.write(data)
    else:
        print(data, end="")


if __name__ == "__main__":
    main()
