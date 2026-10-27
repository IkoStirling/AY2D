#!/usr/bin/env python3
"""Pack metadata.json PNG-sequence ZIPs into AliyatSpriteClips2D v1.

Requires Pillow. The source ZIPs are read without extracting arbitrary paths.
The output directory must be new, so an import failure cannot replace an
existing game's assets. An optional authoring sidecar preserves timing, pivots,
cues and sockets across reimports; source metadata does not contain them.
"""

from __future__ import annotations

import argparse
import io
import json
import re
import shutil
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

from PIL import Image

DEFAULT_ATLAS_SIZE = 2048
ALLOWED_ATLAS_SIZES = (512, 1024, 2048, 4096)
MAX_FRAME_BYTES = 32 * 1024 * 1024
MAX_SOURCE_BYTES = 512 * 1024 * 1024
PADDING = 2


def safe_member(name: str) -> bool:
    path = PurePosixPath(name)
    return bool(name) and not name.startswith("/") and not name.endswith("/") \
        and "\\" not in name and ":" not in name \
        and "//" not in name and "/./" not in name \
        and all(part not in ("", ".", "..") for part in path.parts)


def read_annotations(path: Path | None) -> dict:
    if path is None:
        return {}
    if path.stat().st_size > 1024 * 1024:
        raise ValueError("Annotation document exceeds 1 MiB")
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or set(data) != {"format", "version", "clips"} \
            or data["format"] != "AliyatSpriteClipAnnotations2D" \
            or type(data["version"]) is not int or data["version"] != 1 \
            or not isinstance(data["clips"], dict) or len(data["clips"]) > 256:
        raise ValueError("Invalid sprite clip annotation header")
    return data["clips"]


def valid_name(value: object) -> bool:
    return isinstance(value, str) and 0 < len(value) <= 96 and "\0" not in value


def signed_pair(value: object) -> bool:
    return isinstance(value, list) and len(value) == 2 and all(
        type(item) is int and -8192 <= item <= 16384 for item in value)


def apply_annotations(clips: list[dict], annotations: dict):
    by_name = {clip["name"]: clip for clip in clips}
    if set(annotations) - set(by_name):
        raise ValueError("Annotations reference an unselected clip")
    for name, changes in annotations.items():
        if not isinstance(changes, dict) or not set(changes) <= {"loop", "frames"}:
            raise ValueError(f"Invalid annotation for {name}")
        clip = by_name[name]
        if "loop" in changes:
            if type(changes["loop"]) is not bool:
                raise ValueError(f"Invalid loop flag for {name}")
            clip["loop"] = changes["loop"]
        overrides = changes.get("frames", {})
        if not isinstance(overrides, dict) or len(overrides) > len(clip["frames"]):
            raise ValueError(f"Invalid frame annotations for {name}")
        for index_text, fields in overrides.items():
            if not isinstance(index_text, str) or not re.fullmatch(r"0|[1-9][0-9]*", index_text) \
                    or int(index_text) >= len(clip["frames"]) \
                    or not isinstance(fields, dict) \
                    or not set(fields) <= {"durationMs", "pivot", "cues", "sockets"}:
                raise ValueError(f"Invalid frame annotation index or fields for {name}")
            frame = clip["frames"][int(index_text)]
            if "durationMs" in fields:
                duration = fields["durationMs"]
                if type(duration) is not int or not 1 <= duration <= 60000:
                    raise ValueError(f"Invalid frame duration for {name}")
                frame["durationMs"] = duration
            if "pivot" in fields:
                if not signed_pair(fields["pivot"]):
                    raise ValueError(f"Invalid frame pivot for {name}")
                frame["pivot"] = fields["pivot"]
            if "cues" in fields:
                cues = fields["cues"]
                if not isinstance(cues, list) or len(cues) > 16 \
                        or not all(valid_name(cue) for cue in cues):
                    raise ValueError(f"Invalid frame cues for {name}")
                frame["cues"] = cues
            if "sockets" in fields:
                sockets = fields["sockets"]
                if not isinstance(sockets, dict) or len(sockets) > 16 \
                        or not all(valid_name(socket) and signed_pair(xy)
                                   for socket, xy in sockets.items()):
                    raise ValueError(f"Invalid frame sockets for {name}")
                frame["sockets"] = sockets
        if sum(frame["durationMs"] for frame in clip["frames"]) > 3600000:
            raise ValueError(f"Annotated clip duration exceeds one hour: {name}")


def source_frames(archives: list[Path], selected: set[str], rotations: bool):
    result = []
    seen = set()
    for archive in archives:
        with zipfile.ZipFile(archive) as reader:
            infos = reader.infolist()
            if len(infos) > 16384 or sum(entry.file_size for entry in infos) > MAX_SOURCE_BYTES:
                raise ValueError(f"ZIP budget exceeded: {archive}")
            members = {}
            for entry in infos:
                if not safe_member(entry.filename) or entry.filename in members or \
                        entry.file_size > MAX_FRAME_BYTES:
                    raise ValueError(f"Unsafe or oversized ZIP member: {entry.filename}")
                members[entry.filename] = entry
            if "metadata.json" not in members:
                raise ValueError(f"Missing metadata.json: {archive}")
            metadata = json.loads(reader.read("metadata.json"))
            for state in metadata.get("states", []):
                folder = state["folder"]
                groups = state["frames"]
                for action, directions in groups["animations"].items():
                    for direction, names in directions.items():
                        clip = f"{folder}/{action}/{direction}"
                        if selected and clip not in selected:
                            continue
                        if clip in seen:
                            raise ValueError(f"Duplicate clip: {clip}")
                        seen.add(clip)
                        result.append((clip, [reader.read(members[name]) for name in names
                                              if name in members]))
                        if len(result[-1][1]) != len(names):
                            raise ValueError(f"Missing frame in {clip}")
                if rotations:
                    for direction, name in groups["rotations"].items():
                        clip = f"{folder}/rotation/{direction}"
                        if selected and clip not in selected:
                            continue
                        if clip in seen or name not in members:
                            raise ValueError(f"Duplicate clip or missing rotation: {clip}")
                        seen.add(clip)
                        result.append((clip, [reader.read(name)]))
    missing = selected - seen
    if missing:
        raise ValueError(f"Unknown clip selection: {', '.join(sorted(missing))}")
    if not result:
        raise ValueError("No animation frames selected")
    return result


def extrude(page: Image.Image, image: Image.Image, x: int, y: int):
    """Copy edge pixels into a two-pixel gutter for linear sampling."""
    w, h = image.size
    page.paste(image, (x + PADDING, y + PADDING))
    page.paste(image.crop((0, 0, w, 1)).resize((w, PADDING)),
               (x + PADDING, y))
    page.paste(image.crop((0, h - 1, w, h)).resize((w, PADDING)),
               (x + PADDING, y + PADDING + h))
    page.paste(image.crop((0, 0, 1, h)).resize((PADDING, h)),
               (x, y + PADDING))
    page.paste(image.crop((w - 1, 0, w, h)).resize((PADDING, h)),
               (x + PADDING + w, y + PADDING))
    for cx, cy, dx, dy in ((0, 0, x, y), (w - 1, 0, x + PADDING + w, y),
                           (0, h - 1, x, y + PADDING + h),
                           (w - 1, h - 1, x + PADDING + w, y + PADDING + h)):
        page.paste(image.crop((cx, cy, cx + 1, cy + 1)).resize((PADDING, PADDING)),
                   (dx, dy))


def import_clips(archives: list[Path], output: Path, prefix: str,
                 basename: str, duration_ms: int, selected: set[str],
                 rotations: bool, once: set[str],
                 annotations: Path | None = None,
                 atlas_size: int = DEFAULT_ATLAS_SIZE):
    if output.exists():
        raise ValueError(f"Output directory already exists: {output}")
    if not safe_member(prefix) or not re.fullmatch(r"[a-zA-Z0-9_-]+", basename):
        raise ValueError("Asset prefix or basename is unsafe")
    if not 1 <= duration_ms <= 60000:
        raise ValueError("Duration must be 1..60000 ms")
    if atlas_size not in ALLOWED_ATLAS_SIZES:
        raise ValueError("Atlas size must be 512, 1024, 2048 or 4096")
    authoring = read_annotations(annotations)
    clips = source_frames(archives, selected, rotations)
    if once - {name for name, _ in clips}:
        raise ValueError("--once names an unselected clip")
    if len(clips) > 256 or sum(len(images) for _, images in clips) > 16384:
        raise ValueError("Clip or frame budget exceeded")
    if any(len(images) > 4096 or len(images) * duration_ms > 3600000
           for _, images in clips):
        raise ValueError("Per-clip frame or duration budget exceeded")
    parent = output.parent
    parent.mkdir(parents=True, exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix=f".{basename}-", dir=parent))
    try:
        pages = []
        authored = []
        page = Image.new("RGBA", (atlas_size, atlas_size), (0, 0, 0, 0))
        cursor_x = cursor_y = row_height = used_x = used_y = 0

        def flush():
            nonlocal page, cursor_x, cursor_y, row_height, used_x, used_y
            if not used_x:
                return
            if len(pages) >= 64:
                raise ValueError("Atlas page budget exceeded")
            index = len(pages)
            filename = f"{basename}_page_{index:03d}.png"
            page.crop((0, 0, used_x, used_y)).save(staging / filename, optimize=True)
            pages.append({"texture": f"{prefix}/{filename}",
                          "width": used_x, "height": used_y})
            page = Image.new("RGBA", (atlas_size, atlas_size), (0, 0, 0, 0))
            cursor_x = cursor_y = row_height = used_x = used_y = 0

        for name, images in clips:
            frames = []
            for payload in images:
                with Image.open(io.BytesIO(payload)) as opened:
                    opened.load()
                    original = opened.convert("RGBA")
                canvas_w, canvas_h = original.size
                if canvas_w > 8192 or canvas_h > 8192:
                    raise ValueError(f"Oversized image in {name}")
                bounds = original.getchannel("A").getbbox()
                if bounds is None:
                    bounds = (0, 0, 1, 1)
                crop = original.crop(bounds)
                width, height = crop.size
                padded_w, padded_h = width + 2 * PADDING, height + 2 * PADDING
                if padded_w > atlas_size or padded_h > atlas_size:
                    raise ValueError(f"Frame exceeds atlas page in {name}")
                if cursor_x + padded_w > atlas_size:
                    cursor_y += row_height
                    cursor_x = row_height = 0
                if cursor_y + padded_h > atlas_size:
                    flush()
                extrude(page, crop, cursor_x, cursor_y)
                x, y = cursor_x + PADDING, cursor_y + PADDING
                cursor_x += padded_w
                row_height = max(row_height, padded_h)
                used_x = max(used_x, cursor_x)
                used_y = max(used_y, cursor_y + row_height)
                frames.append({"page": len(pages), "rect": [x, y, width, height],
                               "canvas": [canvas_w, canvas_h],
                               "trim": [bounds[0], bounds[1]],
                               "pivot": [canvas_w // 2, canvas_h - 1],
                               "durationMs": duration_ms})
            authored.append({"name": name, "loop": name not in once,
                             "frames": frames})
        flush()
        apply_annotations(authored, authoring)
        document = {"format": "AliyatSpriteClips2D", "version": 1,
                    "pages": pages, "clips": authored}
        (staging / f"{basename}.spc").write_text(
            json.dumps(document, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        staging.rename(output)
        return document
    except Exception:
        shutil.rmtree(staging, ignore_errors=True)
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archives", type=Path, nargs="+")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--asset-prefix", required=True,
                        help="project asset-root-relative path of atlas pages")
    parser.add_argument("--basename", default="actor")
    parser.add_argument("--duration-ms", type=int, default=100)
    parser.add_argument("--atlas-size", type=int, default=DEFAULT_ATLAS_SIZE,
                        choices=ALLOWED_ATLAS_SIZES,
                        help="maximum square atlas page size (default: 2048)")
    parser.add_argument("--clip", action="append", default=[],
                        help="select a named state/action/direction; repeatable")
    parser.add_argument("--once", action="append", default=[],
                        help="mark a selected clip as one-shot")
    parser.add_argument("--rotations", action="store_true")
    parser.add_argument("--annotations", type=Path,
                        help="optional authoring JSON for per-frame timing, pivots, cues and sockets")
    args = parser.parse_args()
    result = import_clips(args.archives, args.output, args.asset_prefix,
                          args.basename, args.duration_ms, set(args.clip),
                          args.rotations, set(args.once), args.annotations,
                          args.atlas_size)
    print(f"Wrote {len(result['clips'])} clips, "
          f"{sum(len(c['frames']) for c in result['clips'])} frames, "
          f"{len(result['pages'])} atlas pages to {args.output}")


if __name__ == "__main__":
    main()
