#!/usr/bin/env python3
"""Pack metadata.json PNG-sequence ZIPs or directories into AliyatSpriteClips2D v1.

Requires Pillow. ZIPs are read without extraction; directories reject links.
The output directory must be new, so an import failure cannot replace an
existing game's assets. An optional authoring sidecar preserves timing, pivots,
cues and sockets across reimports; source metadata does not contain them.
`--retarget-from` transfers timing and scaled coordinates from an older .spc
when corresponding frames are exported at a different resolution.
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


def read_retarget_reference(path: Path | None) -> dict:
    if path is None:
        return {}
    if path.stat().st_size > 8 * 1024 * 1024:
        raise ValueError("Retarget reference exceeds 8 MiB")
    document = json.loads(path.read_text(encoding="utf-8"))
    clips = document.get("clips") if isinstance(document, dict) else None
    if not isinstance(document, dict) or \
            document.get("format") != "AliyatSpriteClips2D" or \
            type(document.get("version")) is not int or \
            document["version"] != 1 or not isinstance(clips, list) or \
            not 1 <= len(clips) <= 256:
        raise ValueError("Invalid sprite clip retarget reference")
    indexed = {}
    for clip in clips:
        if not isinstance(clip, dict) or not valid_name(clip.get("name")) or \
                clip["name"] in indexed or type(clip.get("loop")) is not bool or \
                not isinstance(clip.get("frames"), list) or \
                not 1 <= len(clip["frames"]) <= 4096:
            raise ValueError("Invalid reference clip")
        for frame in clip["frames"]:
            if not isinstance(frame, dict) or not isinstance(frame.get("canvas"), list) or \
                    len(frame["canvas"]) != 2 or \
                    any(type(value) is not int or not 1 <= value <= 8192
                        for value in frame["canvas"]) or \
                    not signed_pair(frame.get("pivot")) or \
                    type(frame.get("durationMs")) is not int or \
                    not 1 <= frame["durationMs"] <= 60000:
                raise ValueError("Invalid reference frame")
            cues = frame.get("cues", [])
            sockets = frame.get("sockets", {})
            if not isinstance(cues, list) or len(cues) > 16 or \
                    not all(valid_name(cue) for cue in cues) or \
                    not isinstance(sockets, dict) or len(sockets) > 16 or \
                    not all(valid_name(name) and signed_pair(point)
                                for name, point in sockets.items()):
                raise ValueError("Invalid reference cues or sockets")
        if sum(frame["durationMs"] for frame in clip["frames"]) > 3600000:
            raise ValueError("Reference clip duration exceeds one hour")
        indexed[clip["name"]] = clip
    return indexed


def valid_name(value: object) -> bool:
    return isinstance(value, str) and 0 < len(value) <= 96 and "\0" not in value


def signed_pair(value: object) -> bool:
    return isinstance(value, list) and len(value) == 2 and all(
        type(item) is int and -8192 <= item <= 16384 for item in value)


def retarget_coordinate(value: int, old_size: int, new_size: int) -> int:
    magnitude = (abs(value) * new_size + old_size // 2) // old_size
    return magnitude if value >= 0 else -magnitude


def apply_retarget_reference(clips: list[dict], reference: dict):
    """Transfer by clip name and frame index, scaling pixel coordinates."""
    for clip in clips:
        name = clip["name"]
        old_clip = reference.get(name)
        if old_clip is None or len(old_clip["frames"]) != len(clip["frames"]):
            raise ValueError(f"Retarget clip or frame count mismatch: {name}")
        clip["loop"] = old_clip["loop"]
        for old, new in zip(old_clip["frames"], clip["frames"]):
            old_w, old_h = old["canvas"]
            new_w, new_h = new["canvas"]
            def scale(point: list[int]) -> list[int]:
                return [retarget_coordinate(point[0], old_w, new_w),
                        retarget_coordinate(point[1], old_h, new_h)]
            new["pivot"] = scale(old["pivot"])
            new["durationMs"] = old["durationMs"]
            if "cues" in old:
                new["cues"] = list(old["cues"])
            if "sockets" in old:
                new["sockets"] = {key: scale(point)
                                  for key, point in old["sockets"].items()}
            if not signed_pair(new["pivot"]) or \
                    any(not signed_pair(point)
                        for point in new.get("sockets", {}).values()):
                raise ValueError(f"Retargeted coordinates exceed format: {name}")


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


def source_frames(sources: list[Path], selected: set[str], rotations: bool):
    result = []
    seen = set()
    frame_count = 0

    def append_clips(metadata: dict, read_member):
        nonlocal frame_count
        if not isinstance(metadata, dict) or \
                not isinstance(metadata.get("states"), list):
            raise ValueError("Invalid frame source metadata")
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
                    if not valid_name(clip) or not isinstance(names, list) or \
                            not 1 <= len(names) <= 4096 or \
                            len(result) >= 256 or \
                            len(names) > 16384 - frame_count:
                        raise ValueError(f"Clip or frame budget exceeded: {clip}")
                    seen.add(clip)
                    result.append((clip, [read_member(name) for name in names]))
                    frame_count += len(names)
            if rotations:
                for direction, name in groups["rotations"].items():
                    clip = f"{folder}/rotation/{direction}"
                    if selected and clip not in selected:
                        continue
                    if clip in seen:
                        raise ValueError(f"Duplicate clip: {clip}")
                    if not valid_name(clip) or len(result) >= 256 or \
                            frame_count >= 16384:
                        raise ValueError(f"Clip or frame budget exceeded: {clip}")
                    seen.add(clip)
                    result.append((clip, [read_member(name)]))
                    frame_count += 1

    for source in sources:
        if source.is_dir():
            if source.is_symlink():
                raise ValueError(f"Linked frame directory is not allowed: {source}")
            root = source.resolve(strict=True)
            total_bytes = 0

            def read_directory_member(name: str) -> bytes:
                nonlocal total_bytes
                if not safe_member(name):
                    raise ValueError(f"Unsafe frame path: {name}")
                path = root
                for part in Path(name).parts:
                    path = path / part
                    if path.is_symlink():
                        raise ValueError(f"Linked frame path is not allowed: {name}")
                if not path.is_file():
                    raise ValueError(f"Missing frame: {name}")
                size = path.stat().st_size
                if size > MAX_FRAME_BYTES or size > MAX_SOURCE_BYTES - total_bytes:
                    raise ValueError(f"Frame directory budget exceeded: {name}")
                with path.open("rb") as reader:
                    payload = reader.read(size + 1)
                if len(payload) != size:
                    raise ValueError(f"Frame changed during read: {name}")
                total_bytes += size
                return payload

            metadata = json.loads(read_directory_member("metadata.json"))
            append_clips(metadata, read_directory_member)
        else:
            with zipfile.ZipFile(source) as reader:
                infos = reader.infolist()
                if len(infos) > 16384 or \
                        sum(entry.file_size for entry in infos) > MAX_SOURCE_BYTES:
                    raise ValueError(f"ZIP budget exceeded: {source}")
                members = {}
                for entry in infos:
                    if not safe_member(entry.filename) or \
                            entry.filename in members or \
                            entry.file_size > MAX_FRAME_BYTES:
                        raise ValueError(
                            f"Unsafe or oversized ZIP member: {entry.filename}")
                    members[entry.filename] = entry
                if "metadata.json" not in members:
                    raise ValueError(f"Missing metadata.json: {source}")

                def read_zip_member(name: str) -> bytes:
                    if name not in members:
                        raise ValueError(f"Missing frame: {name}")
                    return reader.read(members[name])

                metadata = json.loads(read_zip_member("metadata.json"))
                append_clips(metadata, read_zip_member)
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
                 atlas_size: int = DEFAULT_ATLAS_SIZE,
                 pivot_visible_bottom: bool = False,
                 retarget_from: Path | None = None):
    if output.exists():
        raise ValueError(f"Output directory already exists: {output}")
    if not safe_member(prefix) or not re.fullmatch(r"[a-zA-Z0-9_-]+", basename):
        raise ValueError("Asset prefix or basename is unsafe")
    if not 1 <= duration_ms <= 60000:
        raise ValueError("Duration must be 1..60000 ms")
    if atlas_size not in ALLOWED_ATLAS_SIZES:
        raise ValueError("Atlas size must be 512, 1024, 2048 or 4096")
    if retarget_from is not None and (once or pivot_visible_bottom):
        raise ValueError("Retargeting owns loop and pivot defaults; omit --once and --pivot-visible-bottom")
    authoring = read_annotations(annotations)
    reference = read_retarget_reference(retarget_from)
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
            visible_bottoms = []
            canvas_heights = set()
            for payload in images:
                with Image.open(io.BytesIO(payload)) as opened:
                    opened.load()
                    original = opened.convert("RGBA")
                canvas_w, canvas_h = original.size
                canvas_heights.add(canvas_h)
                if canvas_w > 8192 or canvas_h > 8192:
                    raise ValueError(f"Oversized image in {name}")
                bounds = original.getchannel("A").getbbox()
                if bounds is not None:
                    visible_bottoms.append(bounds[3] - 1)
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
            if pivot_visible_bottom and visible_bottoms:
                if len(canvas_heights) != 1:
                    raise ValueError(f"Visible-bottom pivot needs one canvas height: {name}")
                baseline = max(visible_bottoms)
                for frame in frames:
                    frame["pivot"][1] = baseline
            authored.append({"name": name, "loop": name not in once,
                             "frames": frames})
        flush()
        if retarget_from is not None:
            apply_retarget_reference(authored, reference)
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
    parser.add_argument("archives", type=Path, nargs="+",
                        help="metadata.json PNG-frame ZIPs or directories")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--asset-prefix", required=True,
                        help="project asset-root-relative path of atlas pages")
    parser.add_argument("--basename", default="actor")
    parser.add_argument("--duration-ms", type=int, default=100)
    parser.add_argument("--atlas-size", type=int, default=DEFAULT_ATLAS_SIZE,
                        choices=ALLOWED_ATLAS_SIZES,
                        help="maximum square atlas page size (default: 2048)")
    parser.add_argument("--pivot-visible-bottom", action="store_true",
                        help="use each clip's lowest visible alpha pixel as a shared pivot Y")
    parser.add_argument("--retarget-from", type=Path,
                        help="transfer timing, cues and scaled pivots/sockets from an older .spc")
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
                          args.atlas_size, args.pivot_visible_bottom,
                          args.retarget_from)
    print(f"Wrote {len(result['clips'])} clips, "
          f"{sum(len(c['frames']) for c in result['clips'])} frames, "
          f"{len(result['pages'])} atlas pages to {args.output}")


if __name__ == "__main__":
    main()
