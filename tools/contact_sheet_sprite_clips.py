#!/usr/bin/env python3
"""Render a bounded PNG contact sheet for validated sprite clip bundles.

Each named clip shows its first, middle and last frame on a shared pivot within
the card. The source document and atlas images are never modified.
"""

from __future__ import annotations

import argparse
import base64
import math
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from sprite_clip_workbench import build_payload

MAX_OUTPUT_PIXELS = 64 * 1024 * 1024


def selected_indices(frame_count: int) -> list[int]:
    return sorted({0, (frame_count - 1) // 2, frame_count - 1})


def make_contact_sheet(manifest: Path, asset_root: Path,
                       columns: int = 4, scale: int = 2) -> Image.Image:
    if not 1 <= columns <= 8 or not 1 <= scale <= 4:
        raise ValueError("Columns must be 1..8 and scale 1..4")
    payload = build_payload(manifest, asset_root)
    document = payload["document"]
    pages = []
    for encoded in payload["images"]:
        with Image.open(BytesIO(base64.b64decode(encoded.split(",", 1)[1],
                                                    validate=True))) as image:
            pages.append(image.convert("RGBA"))
    selected = [[clip["frames"][index] for index in
                 selected_indices(len(clip["frames"]))]
                for clip in document["clips"]]
    all_frames = [frame for frames in selected for frame in frames]
    left = max(0, *(frame["pivot"][0] - frame["trim"][0]
                    for frame in all_frames))
    right = max(0, *(frame["trim"][0] + frame["rect"][2] - frame["pivot"][0]
                     for frame in all_frames))
    top = max(0, *(frame["pivot"][1] - frame["trim"][1]
                   for frame in all_frames))
    bottom = max(0, *(frame["trim"][1] + frame["rect"][3] - frame["pivot"][1]
                      for frame in all_frames))
    cell_width = max(1, left + right) * scale
    cell_height = max(1, top + bottom) * scale
    padding, gap, card_gap = 12, 8, 12
    label_height, index_height = 26, 19
    card_width = padding * 2 + cell_width * 3 + gap * 2
    card_height = padding * 2 + label_height + cell_height + index_height
    rows = math.ceil(len(selected) / columns)
    width = padding * 2 + columns * card_width + (columns - 1) * card_gap
    height = padding * 2 + rows * card_height + (rows - 1) * card_gap
    if width > 16384 or height > 16384 or width * height > MAX_OUTPUT_PIXELS:
        raise ValueError("Contact sheet exceeds 64 Mi pixels or 16384-pixel axis")
    sheet = Image.new("RGBA", (width, height), (25, 28, 34, 255))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    for clip_index, (clip, frames) in enumerate(zip(document["clips"], selected)):
        row, column = divmod(clip_index, columns)
        card_x = padding + column * (card_width + card_gap)
        card_y = padding + row * (card_height + card_gap)
        draw.rounded_rectangle((card_x, card_y,
                                card_x + card_width - 1,
                                card_y + card_height - 1),
                               radius=5, fill=(47, 52, 62, 255),
                               outline=(90, 99, 115, 255))
        draw.text((card_x + padding, card_y + padding), clip["name"],
                  fill=(238, 242, 247, 255), font=font)
        for slot, frame in enumerate(frames):
            x, y, frame_width, frame_height = frame["rect"]
            crop = pages[frame["page"]].crop((x, y, x + frame_width,
                                              y + frame_height))
            if scale != 1:
                crop = crop.resize((frame_width * scale, frame_height * scale),
                                   Image.Resampling.NEAREST)
            cell_x = card_x + padding + slot * (cell_width + gap)
            cell_y = card_y + padding + label_height
            draw.rectangle((cell_x, cell_y,
                            cell_x + cell_width - 1,
                            cell_y + cell_height - 1),
                           fill=(69, 73, 81, 255))
            target_x = cell_x + (left + frame["trim"][0] - frame["pivot"][0]) * scale
            target_y = cell_y + (top + frame["trim"][1] - frame["pivot"][1]) * scale
            sheet.alpha_composite(crop, (target_x, target_y))
            index = selected_indices(len(clip["frames"]))[slot]
            draw.text((cell_x, cell_y + cell_height + 2),
                      f"{index + 1}/{len(clip['frames'])}",
                      fill=(177, 189, 205, 255), font=font)
    return sheet


def make_clip_timeline(manifest: Path, asset_root: Path, clip_name: str,
                       columns: int = 8, scale: int = 2) -> Image.Image:
    """Show every authored frame of one clip against a fixed pivot line."""
    if not 1 <= columns <= 12 or not 1 <= scale <= 4:
        raise ValueError("Columns must be 1..12 and scale 1..4")
    payload = build_payload(manifest, asset_root)
    document = payload["document"]
    clip = next((item for item in document["clips"]
                 if item["name"] == clip_name), None)
    if clip is None:
        raise ValueError(f"Unknown clip: {clip_name}")
    pages = []
    for encoded in payload["images"]:
        with Image.open(BytesIO(base64.b64decode(encoded.split(",", 1)[1],
                                                    validate=True))) as image:
            pages.append(image.convert("RGBA"))
    frames = clip["frames"]
    left = max(0, *(frame["pivot"][0] - frame["trim"][0]
                    for frame in frames))
    right = max(0, *(frame["trim"][0] + frame["rect"][2] - frame["pivot"][0]
                     for frame in frames))
    top = max(0, *(frame["pivot"][1] - frame["trim"][1]
                   for frame in frames))
    bottom = max(0, *(frame["trim"][1] + frame["rect"][3] - frame["pivot"][1]
                      for frame in frames))
    cell_width = max(1, left + right) * scale
    cell_height = max(1, top + bottom) * scale
    padding, gap, label_height, title_height = 12, 8, 21, 32
    columns = min(columns, len(frames))
    rows = math.ceil(len(frames) / columns)
    card_width = cell_width + padding * 2
    card_height = cell_height + padding * 2 + label_height
    width = padding * 2 + columns * card_width + (columns - 1) * gap
    height = padding * 2 + title_height + rows * card_height + (rows - 1) * gap
    if width > 16384 or height > 16384 or width * height > MAX_OUTPUT_PIXELS:
        raise ValueError("Timeline exceeds 64 Mi pixels or 16384-pixel axis")
    sheet = Image.new("RGBA", (width, height), (25, 28, 34, 255))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()
    draw.text((padding, padding),
              f"{clip['name']} | {len(frames)} frames | " +
              ("loop" if clip["loop"] else "once"),
              fill=(238, 242, 247, 255), font=font)
    for index, frame in enumerate(frames):
        row, column = divmod(index, columns)
        card_x = padding + column * (card_width + gap)
        card_y = padding + title_height + row * (card_height + gap)
        draw.rounded_rectangle((card_x, card_y,
                                card_x + card_width - 1,
                                card_y + card_height - 1),
                               radius=5, fill=(47, 52, 62, 255),
                               outline=(90, 99, 115, 255))
        cell_x, cell_y = card_x + padding, card_y + padding
        draw.rectangle((cell_x, cell_y,
                        cell_x + cell_width - 1,
                        cell_y + cell_height - 1),
                       fill=(69, 73, 81, 255))
        baseline = cell_y + top * scale
        draw.line((cell_x, baseline, cell_x + cell_width - 1, baseline),
                  fill=(55, 121, 139, 255))
        x, y, frame_width, frame_height = frame["rect"]
        crop = pages[frame["page"]].crop((x, y, x + frame_width,
                                          y + frame_height))
        if scale != 1:
            crop = crop.resize((frame_width * scale, frame_height * scale),
                               Image.Resampling.NEAREST)
        target_x = cell_x + (left + frame["trim"][0] - frame["pivot"][0]) * scale
        target_y = cell_y + (top + frame["trim"][1] - frame["pivot"][1]) * scale
        sheet.alpha_composite(crop, (target_x, target_y))
        cues = ",".join(frame.get("cues", []))
        label = f"{index + 1}/{len(frames)}  {frame['durationMs']}ms"
        if cues:
            label += f"  {cues}"
        draw.text((cell_x, cell_y + cell_height + 3), label,
                  fill=(177, 189, 205, 255), font=font)
    return sheet


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True,
                        help="new PNG file; never overwrites")
    parser.add_argument("--columns", type=int,
                        help="4 for clip overview, 8 for a clip timeline by default")
    parser.add_argument("--scale", type=int, default=2)
    parser.add_argument("--clip-timeline", help="render every frame of this clip")
    args = parser.parse_args()
    sheet = (make_clip_timeline(args.manifest, args.asset_root,
                                args.clip_timeline,
                                args.columns if args.columns is not None else 8,
                                args.scale)
             if args.clip_timeline else
             make_contact_sheet(args.manifest, args.asset_root,
                                args.columns if args.columns is not None else 4,
                                args.scale))
    with args.output.open("xb") as stream:
        sheet.save(stream, format="PNG")
    print(f"Wrote {sheet.width}x{sheet.height} sprite contact sheet to {args.output}")


if __name__ == "__main__":
    main()
