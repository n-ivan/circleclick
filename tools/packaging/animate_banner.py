"""Add a looping material animation to bannertool's picture banner."""

import argparse
import struct
from pathlib import Path


CGFX_HEADER_SIZE = 0x14
DICTIONARY_TABLE = 0x1C
DICTIONARY_COUNT = 16
MATERIAL_ANIMATIONS = 10
FRAMES = 120
KEYFRAMES = ((0, 0), (36, 0.036), (84, -0.028), (FRAMES, 0))


def decompress_lz11(source):
    if source[0] != 0x11:
        raise ValueError("expected an LZ11-compressed CGFX model")
    size = int.from_bytes(source[1:4], "little")
    cursor = 4
    if size == 0:
        size = struct.unpack_from("<I", source, cursor)[0]
        cursor += 4

    output = bytearray()
    while len(output) < size:
        flags = source[cursor]
        cursor += 1
        for bit in range(7, -1, -1):
            if len(output) == size:
                break
            if flags & (1 << bit) == 0:
                output.append(source[cursor])
                cursor += 1
                continue

            first, second = source[cursor], source[cursor + 1]
            cursor += 2
            mode = first >> 4
            if mode == 0:
                length = ((first & 15) << 4 | second >> 4) + 17
                last = source[cursor]
                cursor += 1
            elif mode == 1:
                third, last = source[cursor], source[cursor + 1]
                cursor += 2
                length = ((first & 15) << 12 | second << 4 | third >> 4) + 273
                second = third
            else:
                length = mode + 1
                second, last = first, second

            distance = ((second & 15) << 8 | last) + 1
            if distance > len(output) or len(output) + length > size:
                raise ValueError("invalid LZ11 back-reference")
            for _ in range(length):
                output.append(output[-distance])
    return output


def read_picture_banner(banner):
    if not banner.startswith(b"CBMD"):
        raise ValueError("expected a CBMD picture banner")
    offset = struct.unpack_from("<I", banner, 8)[0]
    return decompress_lz11(banner[offset:])


def set_pointer(data, address, target):
    struct.pack_into("<i", data, address, target - address)


def write_dictionary(data, address, name, value):
    end = data.index(0, name)
    reference_bit = 8 * (end - name - 1) + data[end - 1].bit_length() - 1
    struct.pack_into("<4sIIIHHIIIHHII", data, address, b"DICT", 44, 1,
                     0xFFFFFFFF, 1, 0, 0, 0, reference_bit, 0, 1, 0, 0)
    set_pointer(data, address + 36, name)
    set_pointer(data, address + 40, value)


def animate(picture):
    table_end = DICTIONARY_TABLE + DICTIONARY_COUNT * 8
    material = DICTIONARY_TABLE + MATERIAL_ANIMATIONS * 8
    if (picture[:4] != b"CGFX" or picture[4:12] != bytes.fromhex("fffe140000000005")
            or picture[CGFX_HEADER_SIZE:CGFX_HEADER_SIZE + 4] != b"DATA"
            or struct.unpack_from("<II", picture, material) != (0, 0)):
        raise ValueError("unsupported bannertool picture model")

    # Keep the original model and all pointers within it intact. Only the
    # dictionary table points across the insertion, and IMAG stays aligned.
    dictionary = table_end
    animation = dictionary + 44
    elements = animation + 40
    element = elements + 44
    track = element + 28
    curve = track + 24
    end = curve + 20 + len(KEYFRAMES) * 16
    added = (end - table_end + 127) & ~127
    data = picture[:table_end] + bytearray(added) + picture[table_end:]
    for entry in range(DICTIONARY_TABLE + 4, table_end, 8):
        offset = struct.unpack_from("<i", picture, entry)[0]
        if offset:
            set_pointer(data, entry, entry + offset + added)
    struct.pack_into("<I", data, 0x0C, len(data))
    struct.pack_into("<I", data, 0x18, struct.unpack_from("<I", picture, 0x18)[0] + added)

    model_name = data.index(b"COMMON\0", end)
    group_name = data.index(b"MaterialAnimation\0", end)
    channel_name = data.index(b'Materials["mt_banner"].TextureCoordinators[0].Translate\0', end)
    struct.pack_into("<I", data, material, 1)
    set_pointer(data, material + 4, dictionary)
    write_dictionary(data, dictionary, model_name, animation)
    struct.pack_into("<4sIIIIfIIII", data, animation, b"CANM", 0x05000000,
                     0, 0, 1, FRAMES, 1, 0, 0, 0)
    set_pointer(data, animation + 8, model_name)
    set_pointer(data, animation + 12, group_name)
    set_pointer(data, animation + 28, elements)
    write_dictionary(data, elements, channel_name, element)

    # The vector's U channel is constant. Only the V channel is keyframed.
    struct.pack_into("<IIIIIfI", data, element, 1, 0, 0, 0, 3, 0, 0)
    set_pointer(data, element + 4, channel_name)
    set_pointer(data, element + 8, channel_name)
    set_pointer(data, element + 24, track)
    struct.pack_into("<ffBBHIII", data, track, 0, FRAMES, 0, 0, 0, 4, 1, 0)
    set_pointer(data, track + 20, curve)
    struct.pack_into("<ffIIf", data, curve, 0, FRAMES, 8, len(KEYFRAMES), 1 / FRAMES)
    for index, (frame, value) in enumerate(KEYFRAMES):
        struct.pack_into("<ffff", data, curve + 20 + index * 16, frame, value, 0, 0)
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("picture_banner", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        args.output.write_bytes(animate(read_picture_banner(args.picture_banner.read_bytes())))
    except (OSError, ValueError, IndexError, struct.error) as error:
        parser.exit(1, f"Banner animation failed: {error}\n")


if __name__ == "__main__":
    main()
