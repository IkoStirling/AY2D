#!/usr/bin/env python3
"""Derive an exact-color sprite clip variant without changing source art.

The palette is JSON: {"format":"AliyatSpritePaletteSwap2D","version":1,
"colors":[{"from":"#RRGGBB","to":"#RRGGBB"}]}.
RGB matches are exact; alpha, frame geometry, timing, cues and sockets remain.
The output directory is a new asset root containing an .spc and PNG pages.
"""

from __future__ import annotations

import argparse
import base64
import json
import os
import re
import shutil
import tempfile
from pathlib import Path

from PIL import Image

from import_sprite_clips import safe_member
from sprite_clip_workbench import build_payload

HEX_COLOR = re.compile(r"^#[0-9A-Fa-f]{6}$")


def read_palette(path: Path) -> list[tuple[int, int]]:
    if path.stat().st_size > 1024 * 1024:
        raise ValueError("Palette document exceeds 1 MiB")
    value = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(value, dict) or set(value) != {"format", "version", "colors"} \
            or value["format"] != "AliyatSpritePaletteSwap2D" \
            or type(value["version"]) is not int or value["version"] != 1 \
            or not isinstance(value["colors"], list) \
            or not 1 <= len(value["colors"]) <= 256:
        raise ValueError("Invalid palette document")
    result = []
    seen = set()
    for entry in value["colors"]:
        if not isinstance(entry, dict) or set(entry) != {"from", "to"} \
                or not all(isinstance(entry[key], str) and HEX_COLOR.fullmatch(entry[key])
                           for key in ("from", "to")):
            raise ValueError("Invalid palette color entry")
        source, target = int(entry["from"][1:], 16), int(entry["to"][1:], 16)
        if source in seen or source == target:
            raise ValueError("Duplicate or unchanged source palette color")
        seen.add(source)
        result.append((source, target))
    return result


def recolor_rgba(image: Image.Image,
                 colors: list[tuple[int, int]]) -> tuple[Image.Image, list[int]]:
    rgba = image.convert("RGBA")
    pixels = bytearray(rgba.tobytes())
    lookup = {source: (index, target) for index, (source, target) in enumerate(colors)}
    counts = [0] * len(colors)
    for offset in range(0, len(pixels), 4):
        rgb = (pixels[offset] << 16) | (pixels[offset + 1] << 8) | pixels[offset + 2]
        match = lookup.get(rgb)
        if match is None:
            continue
        index, target = match
        pixels[offset] = (target >> 16) & 255
        pixels[offset + 1] = (target >> 8) & 255
        pixels[offset + 2] = target & 255
        if pixels[offset + 3] > 0:
            counts[index] += 1
    return Image.frombytes("RGBA", rgba.size, bytes(pixels)), counts


def create_variant(manifest: Path, asset_root: Path, palette: Path,
                   output: Path, asset_prefix: str,
                   basename: str) -> dict:
    if output.exists():
        raise ValueError(f"Output already exists: {output}")
    if not output.parent.is_dir():
        raise ValueError("Output parent does not exist")
    if not safe_member(asset_prefix) or len(asset_prefix) > 1024 \
            or not re.fullmatch(r"[A-Za-z0-9_-]+(?:/[A-Za-z0-9_-]+)*", asset_prefix) \
            or not re.fullmatch(r"[A-Za-z0-9_-]{1,64}", basename):
        raise ValueError("Unsafe output asset prefix or basename")
    payload = build_payload(manifest, asset_root)
    colors = read_palette(palette)
    original = payload["document"]
    document = json.loads(json.dumps(original, ensure_ascii=False))
    paths = []
    for index, page in enumerate(document["pages"]):
        logical = f"{asset_prefix}/{basename}_{index:02d}.png"
        page["texture"] = logical
        paths.append(logical)
    clip_path = f"{asset_prefix}/{basename}.spc"
    staging = Path(tempfile.mkdtemp(prefix=".ay-sprite-variant-", dir=output.parent))
    counts = [0] * len(colors)
    try:
        for index, encoded in enumerate(payload["images"]):
            source_bytes = base64.b64decode(encoded.split(",", 1)[1], validate=True)
            from io import BytesIO
            with Image.open(BytesIO(source_bytes)) as image:
                result, hits = recolor_rgba(image, colors)
            target = staging / paths[index]
            target.parent.mkdir(parents=True, exist_ok=True)
            result.save(target, format="PNG")
            counts = [a + b for a, b in zip(counts, hits)]
        if not any(counts):
            raise ValueError("No palette source color occurs in the atlas")
        target_document = staging / clip_path
        target_document.parent.mkdir(parents=True, exist_ok=True)
        target_document.write_text(json.dumps(document, ensure_ascii=False,
                                              separators=(",", ":")) + "\n",
                                   encoding="utf-8")
        build_payload(target_document, staging)
        os.replace(staging, output)
    except BaseException:
        shutil.rmtree(staging)
        raise
    return {"document": clip_path, "pages": len(paths),
            "frames": sum(len(clip["frames"]) for clip in document["clips"]),
            "replacements": [
                {"from": f"#{source:06X}", "to": f"#{target:06X}", "pixels": count}
                for (source, target), count in zip(colors, counts)]}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--palette", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True,
                        help="new directory, treated as a standalone asset root")
    parser.add_argument("--asset-prefix", required=True,
                        help="project-relative folder for derived .spc and PNG pages")
    parser.add_argument("--basename", required=True)
    args = parser.parse_args()
    report = create_variant(args.manifest, args.asset_root, args.palette,
                            args.output, args.asset_prefix, args.basename)
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
