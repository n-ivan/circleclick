"""Check the CircleClick CIA's executable, HOME Menu assets and RomFS payload."""

import argparse
import hashlib
import struct
from pathlib import Path

from animate_banner import DICTIONARY_TABLE, MATERIAL_ANIMATIONS, read_picture_banner


TITLE_ID = 0x000400000F8C1700


def align_cia(offset):
    return (offset + 63) & ~63


def require(condition, message):
    if not condition:
        raise ValueError(message)


def find_content(cia):
    header, kind, version, cert, ticket, tmd, _, size = struct.unpack_from(
        "<IHHIIIIQ", cia
    )
    require(header == 0x2020 and kind == version == 0, "unexpected CIA header")
    require(cia[0x20] == 0x80, "missing primary CIA content")
    offset = align_cia(header)
    for length in (cert, ticket, tmd):
        offset = align_cia(offset + length)
    content = cia[offset : offset + size]
    require(len(content) == size and content[0x100:0x104] == b"NCCH", "invalid NCCH")
    return content


def verify_exefs(exefs, icon, banner):
    entries = {}
    for index in range(10):
        name, offset, size = struct.unpack_from("<8sII", exefs, index * 16)
        if name[0] == 0:
            continue
        start = 0x200 + offset
        entries[name.rstrip(b"\0")] = exefs[start : start + size]
    require(entries.get(b".code"), "CIA has no executable code")
    require(icon.startswith(b"SMDH") and entries.get(b"icon") == icon, "SMDH mismatch")
    require(banner.startswith(b"CBMD") and entries.get(b"banner") == banner, "banner mismatch")


def verify_romfs(romfs, root):
    require(romfs.startswith(b"IVFC"), "CIA has no RomFS")
    files = sorted(path for path in root.rglob("*") if path.is_file())
    require(files, "source RomFS is empty")
    for path in files:
        require(
            path.name.encode("utf-16le") in romfs and path.read_bytes() in romfs,
            f"missing RomFS payload for {path.relative_to(root)}",
        )
    return len(files)


def pointer(data, address):
    return address + struct.unpack_from("<i", data, address)[0]


def verify_motion(banner):
    model = read_picture_banner(banner)
    entry = DICTIONARY_TABLE + MATERIAL_ANIMATIONS * 8
    require(struct.unpack_from("<I", model, entry)[0] == 1, "missing material animation")
    animation = pointer(model, pointer(model, entry + 4) + 40)
    require(model[animation : animation + 4] == b"CANM", "missing animation data")
    loop, frames, channels = struct.unpack_from("<IfI", model, animation + 16)
    require(loop == 1 and frames > 0 and channels == 1, "invalid animation loop")

    element = pointer(model, pointer(model, animation + 28) + 40)
    track = pointer(model, element + 24)
    curve = pointer(model, track + 20)
    key_count = struct.unpack_from("<I", model, curve + 12)[0]
    keys = [struct.unpack_from("<ff", model, curve + 20 + index * 16)
            for index in range(key_count)]
    require(len(keys) >= 3 and keys[0][0] == 0 and keys[-1][0] == frames,
            "missing loop endpoints")
    offsets = [offset for _, offset in keys]
    require(offsets[0] == offsets[-1] and min(offsets) < max(offsets), "missing motion")
    return frames


def verify(cia, icon, banner, romfs, animated):
    content = find_content(cia)
    title_id = struct.unpack_from("<Q", content, 0x118)[0]
    require(title_id == TITLE_ID, f"unexpected title ID {title_id:016X}")
    require(content[0x18D] & 2, "NCCH is non-executable")
    require(content[0x18F] & 4, "NCCH is encrypted")
    priority = content[0x400 + 0xF]
    require(32 <= priority < 64, f"invalid application thread priority {priority}")
    # Bit 20 on a range's end descriptor enables caching, which can hide DSP buffer updates.
    caps = struct.unpack_from("<28I", content, 0x570)
    for start in (0x1FF50000, 0x1FF70000):
        first = 0xFF800000 | (start >> 12)
        require((first, first + 8) in zip(caps, caps[1:]),
                f"DSP memory at {start:#x} must be mapped as uncached read/write I/O")
    block_size = 0x200 << content[0x18E]
    logo_start, logo_count = struct.unpack_from("<II", content, 0x198)
    logo = content[logo_start * block_size : (logo_start + logo_count) * block_size]
    require(len(logo) == 8192 and logo == Path(__file__).with_name("circleclick.lz11").read_bytes(),
            "missing or incorrect native launch logo")
    require(hashlib.sha256(logo).digest() == content[0x130:0x150], "launch logo hash mismatch")
    exefs_start, exefs_count = struct.unpack_from("<II", content, 0x1A0)
    romfs_start, romfs_count = struct.unpack_from("<II", content, 0x1B0)
    exefs = content[exefs_start * block_size : (exefs_start + exefs_count) * block_size]
    embedded_romfs = content[romfs_start * block_size : (romfs_start + romfs_count) * block_size]
    verify_exefs(exefs, icon, banner)
    files = verify_romfs(embedded_romfs, romfs)
    print(f"Verified CIA {title_id:016X}, executable, launch logo, icon, banner and {files} RomFS files.")
    if animated:
        print(f"Verified {verify_motion(banner):g} looping banner animation frames.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("cia", "icon", "banner", "romfs"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--animated", action="store_true")
    args = parser.parse_args()
    try:
        verify(args.cia.read_bytes(), args.icon.read_bytes(), args.banner.read_bytes(),
               args.romfs, args.animated)
    except (OSError, ValueError, IndexError, struct.error) as error:
        parser.exit(1, f"CIA check failed: {error}\n")


if __name__ == "__main__":
    main()
