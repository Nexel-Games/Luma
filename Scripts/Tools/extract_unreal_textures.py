"""Extract the source images of Unreal Engine texture assets (.uasset) as PNGs
that Luma imports as ordinary textures.

An editor .uasset texture keeps the image it was imported from ("source art")
in its bulk data, normally PNG-compressed (TSF_BGRA8 / TSF_G8 / TSF_RGBA16 ...),
sometimes JPEG. UE5 packages often wrap it in an Oodle-compressed bulk-data
buffer; that is decompressed with oo2core.dll from the local Unreal install
(--oodle to point at one). This tool finds that image and writes it out; BGRA
sources (TSF_BGRA8, stored in BGRA order inside the PNG) are re-encoded as
RGB(A), other PNG/JPEG sources are copied unchanged. It does not read cooked
(.uexp/.ubulk platform) data and never runs Unreal.

Normal maps: Unreal uses DirectX-style normals (green = -Y); Luma's material
pipeline expects OpenGL-style (it flips only maps named *_DX). Normal maps are
therefore converted (green channel inverted) unless --keep-normal-green is set.

Naming: TEX_/T_ prefixes and Unreal suffixes are mapped to Luma's texture
names so "Create Material from Textures" recognises the set:
    TEX_MWAM_Snow_col.uasset -> T_MWAM_Snow_BaseColor.png
    TEX_MWAM_Snow_nrm.uasset -> T_MWAM_Snow_Normal.png

Usage:
    python extract_unreal_textures.py <uasset file or folder> [...] --out <folder>
        [--recursive] [--keep-normal-green] [--overwrite] [--dry-run]

Make sure the asset's licence allows using it outside Unreal Engine.
"""

from __future__ import annotations

import argparse
import struct
import sys
import zlib
from pathlib import Path

PNG_SIG = b"\x89PNG\r\n\x1a\n"
JPEG_SOI = b"\xff\xd8\xff"

# Unreal suffix -> (Luma suffix, is normal map)
SUFFIXES = {
    "col": ("BaseColor", False), "color": ("BaseColor", False), "colour": ("BaseColor", False),
    "d": ("BaseColor", False), "diff": ("BaseColor", False), "diffuse": ("BaseColor", False),
    "basecolor": ("BaseColor", False), "albedo": ("BaseColor", False), "bc": ("BaseColor", False),
    "nrm": ("Normal", True), "n": ("Normal", True), "normal": ("Normal", True), "norm": ("Normal", True),
    "rgh": ("Roughness", False), "roughness": ("Roughness", False), "r": ("Roughness", False),
    "ao": ("AO", False), "occlusion": ("AO", False),
    "msk": ("Mask", False), "mask": ("Mask", False), "orm": ("ORM", False), "arm": ("ARM", False),
    "h": ("Height", False), "height": ("Height", False), "disp": ("Height", False),
}


def png_span(data: bytes, start: int) -> int | None:
    """End offset (exclusive) of a well-formed PNG starting at `start`, else None."""
    pos = start + len(PNG_SIG)
    seen_ihdr = False
    while pos + 12 <= len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        ctype = data[pos + 4:pos + 8]
        end = pos + 12 + length
        if end > len(data) or not ctype.isalpha():
            return None
        crc_expected = struct.unpack(">I", data[end - 4:end])[0]
        if zlib.crc32(data[pos + 4:pos + 8 + length]) & 0xFFFFFFFF != crc_expected:
            return None
        if ctype == b"IHDR":
            seen_ihdr = True
        if ctype == b"IEND":
            return end if seen_ihdr else None
        pos = end
    return None


def jpeg_span(data: bytes, start: int) -> int | None:
    """End offset of a JPEG starting at `start` (walks markers to EOI)."""
    pos = start + 2
    while pos + 4 <= len(data):
        if data[pos] != 0xFF:
            return None
        marker = data[pos + 1]
        if marker == 0xD9:
            return pos + 2
        if marker in (0x01,) or 0xD0 <= marker <= 0xD7:
            pos += 2
            continue
        (seg,) = struct.unpack(">H", data[pos + 2:pos + 4])
        pos += 2 + seg
        if marker == 0xDA:  # entropy-coded scan: run to the next real marker
            while pos + 1 < len(data):
                if data[pos] == 0xFF and data[pos + 1] not in (0x00,) and not (0xD0 <= data[pos + 1] <= 0xD7):
                    break
                pos += 1
    return None


def largest_png(data: bytes) -> bytes | None:
    best: bytes | None = None
    i = data.find(PNG_SIG)
    while i != -1:
        end = png_span(data, i)
        if end and (best is None or end - i > len(best)):
            best = data[i:end]
        i = data.find(PNG_SIG, i + 1)
    return best


def largest_jpeg(data: bytes, min_size: int) -> bytes | None:
    best: bytes | None = None
    i = data.find(JPEG_SOI)
    while i != -1:
        end = jpeg_span(data, i)
        if end and end - i >= min_size and (best is None or end - i > len(best)):
            best = data[i:end]
        i = data.find(JPEG_SOI, i + 1)
    return best


# --- Unreal FCompressedBuffer (UE5 virtualized bulk data) ---------------------
# Header (big-endian, 64 bytes): magic u32, crc32 u32, method u8, compressor u8,
# level u8, blockSizeExponent u8, blockCount u32, rawSize u64, compressedSize u64,
# rawHash[32]; then blockCount u32 compressed block sizes, then the blocks.
# A block whose compressed size equals its raw size is stored as-is.
CB_MAGIC = struct.pack(">I", 0xB7756362)
CB_METHOD_NONE, CB_METHOD_OODLE = 0, 3

_oodle = None


def default_oodle_paths() -> list[Path]:
    """oo2core.dll shipped with local Unreal installs (used only to read the user's own assets)."""
    out: list[Path] = []
    for root in (Path(r"C:\Program Files\Epic Games"), Path(r"D:\Program Files\Epic Games"), Path(r"D:\Epic Games")):
        if root.is_dir():
            out += sorted(root.glob("UE_*/Engine/Binaries/**/win-x64/native/oo2core.dll"))
            out += sorted(root.glob("UE_*/Engine/Binaries/Win64/oo2core*.dll"))
    return out


def load_oodle(path: str | None):
    global _oodle
    if _oodle is not None:
        return _oodle
    import ctypes

    candidates = [Path(path)] if path else default_oodle_paths()
    for c in candidates:
        if not c.is_file():
            continue
        lib = ctypes.WinDLL(str(c)) if sys.platform == "win32" else ctypes.CDLL(str(c))
        fn = lib.OodleLZ_Decompress
        fn.restype = ctypes.c_ssize_t
        fn.argtypes = [ctypes.c_void_p, ctypes.c_ssize_t, ctypes.c_void_p, ctypes.c_ssize_t, ctypes.c_int,
                       ctypes.c_int, ctypes.c_int, ctypes.c_void_p, ctypes.c_ssize_t, ctypes.c_void_p,
                       ctypes.c_void_p, ctypes.c_void_p, ctypes.c_ssize_t, ctypes.c_int]
        _oodle = (ctypes, fn)
        return _oodle
    raise RuntimeError("Oodle-compressed source: oo2core.dll not found (pass --oodle <path to oo2core.dll>)")


def decode_compressed_buffer(data: bytes, at: int, oodle_path: str | None) -> bytes | None:
    if at + 64 > len(data):
        return None
    method, _compressor, _level, block_exp = data[at + 8:at + 12]
    (blocks,) = struct.unpack(">I", data[at + 12:at + 16])
    (raw_size,) = struct.unpack(">Q", data[at + 16:at + 24])
    (comp_size,) = struct.unpack(">Q", data[at + 24:at + 32])
    if method not in (CB_METHOD_NONE, CB_METHOD_OODLE) or at + comp_size > len(data) or raw_size == 0:
        return None
    if method == CB_METHOD_NONE:
        return data[at + 64:at + 64 + raw_size]
    if blocks == 0 or block_exp > 31:
        return None
    sizes = struct.unpack(f">{blocks}I", data[at + 64:at + 64 + 4 * blocks])
    ctypes, decompress = load_oodle(oodle_path)
    out = bytearray()
    pos = at + 64 + 4 * blocks
    block = 1 << block_exp
    for size in sizes:
        want = min(block, raw_size - len(out))
        src = data[pos:pos + size]
        if size == want:
            out += src
        else:
            buf = ctypes.create_string_buffer(want)
            got = decompress(src, size, buf, want, 1, 0, 0, None, 0, None, None, None, 0, 3)
            if got != want:
                raise RuntimeError(f"Oodle decompression failed ({got} of {want} bytes)")
            out += buf.raw
        pos += size
    return bytes(out)


def find_source_image(data: bytes, oodle_path: str | None) -> tuple[str, bytes] | None:
    """The texture's source art: an embedded PNG, one inside a compressed
    bulk-data buffer, or (last) a JPEG source. The package thumbnail (a small
    JPEG) is never taken."""
    png = largest_png(data)
    if png:
        return "png", png
    i = data.find(CB_MAGIC)
    while i != -1:
        payload = decode_compressed_buffer(data, i, oodle_path)
        if payload:
            if payload.startswith(PNG_SIG) and png_span(payload, 0):
                return "png", payload[:png_span(payload, 0)]
            if payload.startswith(JPEG_SOI):
                return "jpg", payload
        i = data.find(CB_MAGIC, i + 1)
    jpg = largest_jpeg(data, 256 * 1024)
    return ("jpg", jpg) if jpg else None


def luma_name(stem: str) -> tuple[str, bool]:
    """Unreal asset name -> (Luma texture name, is normal map)."""
    name = stem
    for prefix in ("TEX_", "Tex_", "T_"):
        if name.startswith(prefix):
            name = name[len(prefix):]
            break
    parts = name.rsplit("_", 1)
    normal = False
    if len(parts) == 2 and parts[1].lower() in SUFFIXES:
        suffix, normal = SUFFIXES[parts[1].lower()]
        name = f"{parts[0]}_{suffix}"
    return f"T_{name}", normal


def source_format(data: bytes) -> str:
    """ETextureSourceFormat name from the package name table (e.g. TSF_BGRA8)."""
    i = data.find(b"TSF_")
    if i == -1:
        return ""
    end = data.find(b"\x00", i)
    return data[i:end].decode("ascii", "replace") if end != -1 else ""


def convert_pixels(image_bytes: bytes, swap_rb: bool, flip_g: bool) -> bytes:
    """Re-encode as PNG with R/B swapped (Unreal BGRA sources store their PNG
    in BGRA order) and/or green inverted (DirectX -> OpenGL normals)."""
    from io import BytesIO

    from PIL import Image  # Pillow is needed only when pixels change

    with Image.open(BytesIO(image_bytes)) as img:
        img.load()
        if img.mode not in ("RGB", "RGBA"):
            img = img.convert("RGBA" if "A" in img.mode else "RGB")
        bands = list(img.split())
        if len(bands) < 3:
            raise ValueError(f"image has {len(bands)} channel(s)")
        if swap_rb:
            bands[0], bands[2] = bands[2], bands[0]
        if flip_g:
            bands[1] = bands[1].point(lambda v: 255 - v)
        # A fully opaque alpha carries nothing: drop it.
        if len(bands) == 4 and bands[3].getextrema() == (255, 255):
            bands = bands[:3]
        out = Image.merge("RGBA" if len(bands) == 4 else "RGB", bands)
        buf = BytesIO()
        out.save(buf, format="PNG", compress_level=6)
        return buf.getvalue()


def collect(inputs: list[str], recursive: bool) -> list[Path]:
    files: list[Path] = []
    for raw in inputs:
        p = Path(raw)
        if p.is_dir():
            files += sorted(p.rglob("*.uasset") if recursive else p.glob("*.uasset"))
        elif p.suffix.lower() == ".uasset" and p.is_file():
            files.append(p)
        else:
            print(f"skip: {p} is not a .uasset file or folder", file=sys.stderr)
    return files


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inputs", nargs="+", help=".uasset files or folders")
    ap.add_argument("--out", required=True, help="output folder (e.g. a Luma project's Assets/...)")
    ap.add_argument("--recursive", action="store_true")
    ap.add_argument("--keep-normal-green", action="store_true", help="do not convert DirectX normals")
    ap.add_argument("--overwrite", action="store_true")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--oodle", help="path to oo2core.dll for Oodle-compressed sources (default: search UE installs)")
    args = ap.parse_args()

    out_dir = Path(args.out)
    files = collect(args.inputs, args.recursive)
    if not files:
        print("no .uasset files found", file=sys.stderr)
        return 1
    if not args.dry_run:
        out_dir.mkdir(parents=True, exist_ok=True)

    failed = 0
    for f in files:
        data = f.read_bytes()
        if b"Texture2D" not in data:
            print(f"skip: {f.name} (not a Texture2D asset)")
            continue
        try:
            found = find_source_image(data, args.oodle)
        except Exception as e:  # noqa: BLE001
            print(f"FAIL: {f.name}: {e}")
            failed += 1
            continue
        if not found:
            print(f"FAIL: {f.name}: no PNG/JPEG source found (raw-pixel sources are not supported)")
            failed += 1
            continue
        kind, image = found
        name, normal = luma_name(f.stem)
        fmt = source_format(data)
        flip_g = normal and not args.keep_normal_green
        swap_rb = kind == "png" and fmt in ("TSF_BGRA8", "TSF_BGRE8")
        convert = flip_g or swap_rb
        ext = "png" if convert else kind
        target = out_dir / f"{name}.{ext}"
        if target.exists() and not args.overwrite:
            print(f"skip: {target.name} exists (use --overwrite)")
            continue
        notes = [fmt or "unknown format"]
        if swap_rb:
            notes.append("BGRA -> RGBA")
        if flip_g:
            notes.append("normal DirectX -> OpenGL")
        note = f" ({', '.join(notes)})"
        if args.dry_run:
            print(f"would write {target} [{len(image) / 1e6:.1f} MB {kind}]{note}")
            continue
        try:
            payload = convert_pixels(image, swap_rb, flip_g) if convert else image
        except Exception as e:  # noqa: BLE001 - report and continue with the rest
            print(f"FAIL: {f.name}: {e}")
            failed += 1
            continue
        target.write_bytes(payload)
        print(f"wrote {target.name} [{len(payload) / 1e6:.1f} MB]{note}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
