"""CRC-preserving edits to generated 512-byte Unicode PST test fixtures."""
import struct
import zlib


def crc(data):
    return zlib.crc32(data, 0xffffffff) ^ 0xffffffff


def mutate(data, start, size, checksum, position, delta):
    assert start <= position < start + size
    assert struct.unpack_from("<I", data, checksum)[0] == crc(data[start:start + size])
    result = bytearray(data)
    result[position] ^= delta
    struct.pack_into("<I", result, checksum, crc(result[start:start + size]))
    return result


def leaf_blocks(data):
    # MS-PST 2.2.2.7.7.3, Unicode BBT leaf pages.
    blocks = []
    for page in range(0, len(data), 512):
        if data[page + 496:page + 498] != b"\x80\x80" or data[page + 491]:
            continue
        for i in range(data[page + 488]):
            slot = page + 24 * i
            bid, ib, cb, refs = struct.unpack_from("<QQHH", data, slot)
            blocks.append((page, slot, ib, cb))
    return blocks


def change_block_field(data, marker, offset, delta):
    if data.count(marker) != 1:
        raise AssertionError("Expected a unique synthetic field")
    position = data.index(marker) + offset
    _, _, ib, cb = next(b for b in leaf_blocks(data) if b[2] <= position < b[2] + b[3])
    checksum = ((ib + cb + 16 + 63) // 64) * 64 - 12
    return mutate(data, ib, cb, checksum, position, delta)
