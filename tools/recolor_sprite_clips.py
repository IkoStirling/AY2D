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
FACINGS = {"any", "north", "northEast", "east", "southEast",
           "south", "southWest", "west", "northWest"}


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


def read_routes(path: Path, source_document: str,
                clip_names: set[str]) -> dict:
    if not source_document:
        raise ValueError("Route rebinding requires the source .spc beneath asset root")
    if path.stat().st_size > 256 * 1024:
        raise ValueError("Route document exceeds 256 KiB")
    value = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(value, dict) or set(value) != {
            "format", "version", "clipDocument", "routes"} \
            or value["format"] != "AliyatSpriteClipRoutes2D" \
            or type(value["version"]) is not int or value["version"] != 2 \
            or value["clipDocument"] != source_document \
            or not isinstance(value["routes"], list) \
            or not 1 <= len(value["routes"]) <= 512:
        raise ValueError("Routes must bind the source .spc exactly")
    seen = set()
    for route in value["routes"]:
        if not isinstance(route, dict) or set(route) != {
                "action", "facing", "clip", "mirrorX"} \
                or not isinstance(route["action"], str) \
                or not 1 <= len(route["action"].encode("utf-8")) <= 96 \
                or any(ord(char) < 32 or ord(char) == 127
                       for char in route["action"]) \
                or not isinstance(route["facing"], str) \
                or route["facing"] not in FACINGS \
                or not isinstance(route["clip"], str) \
                or route["clip"] not in clip_names \
                or type(route["mirrorX"]) is not bool:
            raise ValueError("Invalid route entry")
        key = (route["action"], route["facing"])
        if key in seen:
            raise ValueError("Duplicate action/facing route")
        seen.add(key)
    return value


def create_variant(manifest: Path, asset_root: Path, palette: Path,
                   output: Path, asset_prefix: str,
                   basename: str, routes: Path | None = None) -> dict:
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
    bound_routes = (read_routes(routes, payload["clipDocument"],
                                {clip["name"] for clip in original["clips"]})
                    if routes is not None else None)
    document = json.loads(json.dumps(original, ensure_ascii=False))
    paths = []
    for index, page in enumerate(document["pages"]):
        logical = f"{asset_prefix}/{basename}_{index:02d}.png"
        page["texture"] = logical
        paths.append(logical)
    clip_path = f"{asset_prefix}/{basename}.spc"
    if len(clip_path.encode("utf-8")) > 1024 or any(
            len(path.encode("utf-8")) > 512 for path in paths):
        raise ValueError("Output logical path exceeds format bounds")
    route_text = None
    if bound_routes is not None:
        bound_routes["clipDocument"] = clip_path
        route_text = json.dumps(bound_routes, ensure_ascii=False,
                                separators=(",", ":")) + "\n"
        if len(route_text.encode("utf-8")) > 256 * 1024:
            raise ValueError("Derived route document exceeds 256 KiB")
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
        if route_text is not None:
            route_path = staging / asset_prefix / f"{basename}.sproutes"
            route_path.write_text(route_text, encoding="utf-8")
        os.replace(staging, output)
    except BaseException:
        shutil.rmtree(staging)
        raise
    return {"document": clip_path,
            "routes": f"{asset_prefix}/{basename}.sproutes" if routes else None,
            "pages": len(paths),
            "frames": sum(len(clip["frames"]) for clip in document["clips"]),
            "replacements": [
                {"from": f"#{source:06X}", "to": f"#{target:06X}", "pixels": count}
                for (source, target), count in zip(colors, counts)]}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--palette", type=Path, required=True)
    parser.add_argument("--routes", type=Path,
                        help="optional bound version-2 .sproutes to rebind")
    parser.add_argument("--output", type=Path, required=True,
                        help="new directory, treated as a standalone asset root")
    parser.add_argument("--asset-prefix", required=True,
                        help="project-relative folder for derived .spc and PNG pages")
    parser.add_argument("--basename", required=True)
    args = parser.parse_args()
    report = create_variant(args.manifest, args.asset_root, args.palette,
                            args.output, args.asset_prefix, args.basename,
                            args.routes)
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
