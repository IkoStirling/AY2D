#!/usr/bin/env python3
"""Render a named .spc clip as a transparent, pivot-aligned APNG preview.

Requires Pillow. This is an offline authoring check, not a runtime renderer.
The output file must be new; atlas pages are resolved beneath --asset-root.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from PIL import Image

from import_sprite_clips import safe_member

MAX_PREVIEW_PIXELS = 16 * 1024 * 1024
MAX_PREVIEW_TOTAL_PIXELS = 64 * 1024 * 1024
Image.MAX_IMAGE_PIXELS = 64 * 1024 * 1024


def render_clip(manifest: Path, asset_root: Path, clip_name: str,
                output: Path) -> tuple[int, tuple[int, int]]:
    if output.exists():
        raise ValueError(f"Output already exists: {output}")
    if manifest.stat().st_size > 8 * 1024 * 1024:
        raise ValueError("Sprite clip document exceeds 8 MiB")
    document = json.loads(manifest.read_text(encoding="utf-8"))
    if document.get("format") != "AliyatSpriteClips2D" or document.get("version") != 1:
        raise ValueError("Unsupported sprite clip document")
    clips = [clip for clip in document["clips"] if clip["name"] == clip_name]
    if len(clips) != 1 or not 1 <= len(clips[0]["frames"]) <= 4096:
        raise ValueError(f"Missing, duplicate, or oversized clip: {clip_name}")
    clip = clips[0]
    frames = clip["frames"]
    min_x = min(-frame["pivot"][0] for frame in frames)
    min_y = min(-frame["pivot"][1] for frame in frames)
    max_x = max(frame["canvas"][0] - frame["pivot"][0] for frame in frames)
    max_y = max(frame["canvas"][1] - frame["pivot"][1] for frame in frames)
    size = (max_x - min_x, max_y - min_y)
    if size[0] < 1 or size[1] < 1 or size[0] * size[1] > MAX_PREVIEW_PIXELS:
        raise ValueError("Preview canvas exceeds 16 million pixels")
    if size[0] * size[1] * len(frames) > MAX_PREVIEW_TOTAL_PIXELS:
        raise ValueError("Preview animation exceeds 64 million pixels")

    pages: list[Image.Image] = []
    total_page_pixels = 0
    root = asset_root.resolve()
    for page in document["pages"]:
        path = page["texture"]
        if not safe_member(path):
            raise ValueError(f"Unsafe atlas path: {path}")
        source = (root / path).resolve()
        if not source.is_relative_to(root):
            raise ValueError(f"Atlas path escapes asset root: {path}")
        total_page_pixels += page["width"] * page["height"]
        if total_page_pixels > MAX_PREVIEW_TOTAL_PIXELS:
            raise ValueError("Atlas pages exceed 64 million pixels")
        with Image.open(source) as opened:
            opened.load()
            if opened.size != (page["width"], page["height"]):
                raise ValueError(f"Atlas page dimensions differ: {path}")
            pages.append(opened.convert("RGBA"))

    rendered = []
    durations = []
    for frame in frames:
        page_index = frame["page"]
        if type(page_index) is not int or not 0 <= page_index < len(pages):
            raise ValueError("Frame references an invalid atlas page")
        x, y, width, height = frame["rect"]
        page = pages[page_index]
        if min(x, y) < 0 or min(width, height) < 1 or \
                x + width > page.width or y + height > page.height:
            raise ValueError("Frame rectangle exceeds its atlas page")
        duration = frame["durationMs"]
        if type(duration) is not int or not 1 <= duration <= 60000:
            raise ValueError("Frame duration exceeds 1..60000 ms")
        crop = page.crop((x, y, x + width, y + height))
        canvas = Image.new("RGBA", size, (0, 0, 0, 0))
        left = frame["trim"][0] - frame["pivot"][0] - min_x
        top = frame["trim"][1] - frame["pivot"][1] - min_y
        canvas.alpha_composite(crop, (left, top))
        rendered.append(canvas)
        durations.append(duration)
    output.parent.mkdir(parents=True, exist_ok=True)
    rendered[0].save(output, format="PNG", save_all=True,
                     append_images=rendered[1:], duration=durations,
                     loop=0 if clip["loop"] else 1, disposal=2)
    return len(rendered), size


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--clip", required=True)
    parser.add_argument("--output", type=Path, required=True,
                        help="new .png path for transparent APNG")
    args = parser.parse_args()
    count, size = render_clip(args.manifest, args.asset_root,
                              args.clip, args.output)
    print(f"Wrote {count} frames at {size[0]}x{size[1]} to {args.output}")


if __name__ == "__main__":
    main()
