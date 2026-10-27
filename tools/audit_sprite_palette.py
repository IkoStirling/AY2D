#!/usr/bin/env python3
"""Count visible source colors across validated sprite clip frames.

Atlas gutters and unused page space are excluded. A palette map may be supplied
to measure exact-RGB recolor coverage without changing any source art.
"""

from __future__ import annotations

import argparse
import base64
import json
from collections import Counter, defaultdict
from io import BytesIO
from pathlib import Path

from PIL import Image

from recolor_sprite_clips import read_palette
from sprite_clip_workbench import build_payload

MAX_SAMPLED_PIXELS = 64 * 1024 * 1024


def audit_palette(manifest: Path, asset_root: Path, top: int = 32,
                  palette: Path | None = None) -> dict:
    if not 1 <= top <= 256:
        raise ValueError("Top color count must be 1..256")
    payload = build_payload(manifest, asset_root)
    document = payload["document"]
    frames = [frame for clip in document["clips"] for frame in clip["frames"]]
    sampled = sum(frame["rect"][2] * frame["rect"][3] for frame in frames)
    if sampled > MAX_SAMPLED_PIXELS:
        raise ValueError("Frame sample budget exceeds 64 Mi pixels")
    pages = []
    for encoded in payload["images"]:
        with Image.open(BytesIO(base64.b64decode(encoded.split(",", 1)[1],
                                                    validate=True))) as image:
            pages.append(image.convert("RGBA"))
    colors: Counter[int] = Counter()
    clip_names: dict[int, set[str]] = defaultdict(set)
    visible = 0
    for clip in document["clips"]:
        used = set()
        for frame in clip["frames"]:
            x, y, width, height = frame["rect"]
            cropped = pages[frame["page"]].crop((x, y, x + width, y + height))
            rgba = cropped.tobytes()
            for offset in range(0, len(rgba), 4):
                if rgba[offset + 3] == 0:
                    continue
                rgb = (rgba[offset] << 16) | (rgba[offset + 1] << 8) | rgba[offset + 2]
                colors[rgb] += 1
                used.add(rgb)
                visible += 1
        for rgb in used:
            clip_names[rgb].add(clip["name"])
    ordered = sorted(colors.items(), key=lambda entry: (-entry[1], entry[0]))
    result = {
        "format": "AliyatSpritePaletteAudit2D", "version": 1,
        "clips": len(document["clips"]), "frames": len(frames),
        "sampledPixels": sampled, "visiblePixelSamples": visible,
        "distinctRgbColors": len(colors),
        "topColors": [{
            "rgb": f"#{rgb:06X}", "visibleSamples": count,
            "visibleFraction": round(count / visible, 6) if visible else 0.0,
            "clipCount": len(clip_names[rgb])
        } for rgb, count in ordered[:top]]
    }
    if palette is not None:
        mappings = read_palette(palette)
        covered = sum(colors[source] for source, _ in mappings)
        result["mappedVisibleSamples"] = covered
        result["mappedVisibleFraction"] = round(covered / visible, 6) if visible else 0.0
        result["unmatchedMappings"] = [f"#{source:06X}" for source, _ in mappings
                                       if colors[source] == 0]
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--palette", type=Path)
    parser.add_argument("--top", type=int, default=32)
    parser.add_argument("--output", type=Path, required=True,
                        help="new JSON report; never overwrites")
    args = parser.parse_args()
    report = audit_palette(args.manifest, args.asset_root, args.top,
                           args.palette)
    with args.output.open("x", encoding="utf-8") as stream:
        json.dump(report, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    print(f"Audited {report['frames']} frames: {report['distinctRgbColors']} "
          f"colors, {report['visiblePixelSamples']} visible pixel samples")


if __name__ == "__main__":
    main()
