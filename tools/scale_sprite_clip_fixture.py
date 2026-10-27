#!/usr/bin/env python3
"""Create an integer nearest-neighbor sprite bundle for resolution testing.

This is a technical fixture, not a higher-detail redraw. It preserves clip
names, loop modes, frame timing and cues while scaling atlas geometry, logical
canvas coordinates, pivots and sockets. The source bundle is never modified.
"""

from __future__ import annotations

import argparse
import base64
from io import BytesIO
import json
import os
from pathlib import Path
import re
import shutil
import tempfile

from PIL import Image

from recolor_sprite_clips import read_routes
from sprite_clip_workbench import build_payload


def create_fixture(manifest: Path, asset_root: Path, output: Path,
                   asset_prefix: str, basename: str, scale: int,
                   routes: Path | None = None) -> dict:
    if type(scale) is not int or not 2 <= scale <= 4:
        raise ValueError("Scale must be an integer from 2 to 4")
    if output.exists() or output.is_symlink():
        raise ValueError(f"Output already exists: {output}")
    if not output.parent.is_dir():
        raise ValueError("Output parent does not exist")
    if not re.fullmatch(r"[A-Za-z0-9_-]+(?:/[A-Za-z0-9_-]+)*", asset_prefix) \
            or not re.fullmatch(r"[A-Za-z0-9_-]{1,64}", basename):
        raise ValueError("Unsafe output asset prefix or basename")

    payload = build_payload(manifest, asset_root)
    original = payload["document"]
    document = json.loads(json.dumps(original, ensure_ascii=False))
    source_routes = (read_routes(routes, payload["clipDocument"],
                                 {clip["name"] for clip in original["clips"]})
                     if routes is not None else None)
    clip_path = f"{asset_prefix}/{basename}.spc"
    page_paths = [f"{asset_prefix}/{basename}_{index:02d}.png"
                  for index in range(len(document["pages"]))]
    route_path = f"{asset_prefix}/{basename}.sproutes"
    if len(clip_path.encode("utf-8")) > 1024 or any(
            len(path.encode("utf-8")) > 512 for path in page_paths):
        raise ValueError("Output logical path exceeds format bounds")
    if routes is not None and len(route_path.encode("utf-8")) > 512:
        raise ValueError("Output logical path exceeds format bounds")
    total_pixels = 0
    for page, path in zip(document["pages"], page_paths):
        page["width"] *= scale
        page["height"] *= scale
        if page["width"] > 8192 or page["height"] > 8192:
            raise ValueError("Scaled atlas page exceeds engine dimension limit")
        total_pixels += page["width"] * page["height"]
        page["texture"] = path
    if total_pixels > 32 * 1024 * 1024:
        raise ValueError("Scaled atlases exceed 32 Mi pixel fixture limit")
    for clip in document["clips"]:
        for frame in clip["frames"]:
            for key in ("rect", "canvas", "trim", "pivot"):
                frame[key] = [coordinate * scale for coordinate in frame[key]]
            for socket in frame.get("sockets", {}).values():
                socket[0] *= scale
                socket[1] *= scale

    if source_routes is not None:
        source_routes["clipDocument"] = clip_path
    staging = Path(tempfile.mkdtemp(prefix=".ay-sprite-density-", dir=output.parent))
    try:
        for encoded, path, page in zip(payload["images"], page_paths,
                                       document["pages"]):
            source_bytes = base64.b64decode(encoded.split(",", 1)[1],
                                            validate=True)
            with Image.open(BytesIO(source_bytes)) as image:
                enlarged = image.convert("RGBA").resize(
                    (page["width"], page["height"]), Image.Resampling.NEAREST)
            target = staging / path
            target.parent.mkdir(parents=True, exist_ok=True)
            enlarged.save(target, format="PNG")
        target_document = staging / clip_path
        target_document.parent.mkdir(parents=True, exist_ok=True)
        target_document.write_text(json.dumps(document, ensure_ascii=False,
                                              separators=(",", ":")) + "\n",
                                   encoding="utf-8")
        if source_routes is not None:
            (staging / route_path).write_text(
                json.dumps(source_routes, ensure_ascii=False,
                           separators=(",", ":")) + "\n", encoding="utf-8")
        # Decode the output, including every PNG, before publishing it.
        build_payload(target_document, staging)
        os.replace(staging, output)
    except BaseException:
        shutil.rmtree(staging)
        raise
    return {"document": clip_path,
            "routes": route_path if source_routes is not None else None,
            "pages": len(page_paths),
            "frames": sum(len(clip["frames"]) for clip in document["clips"]),
            "scale": scale,
            "rgba8Bytes": total_pixels * 4}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--routes", type=Path)
    parser.add_argument("--output", type=Path, required=True,
                        help="new standalone asset-root directory")
    parser.add_argument("--asset-prefix", required=True)
    parser.add_argument("--basename", required=True)
    parser.add_argument("--scale", type=int, required=True, choices=(2, 3, 4))
    args = parser.parse_args()
    print(json.dumps(create_fixture(args.manifest, args.asset_root,
                                    args.output, args.asset_prefix,
                                    args.basename, args.scale, args.routes),
                     ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
