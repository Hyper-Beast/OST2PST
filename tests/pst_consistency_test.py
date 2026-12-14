"""CRC-valid structural faults in an unencrypted synthetic Unicode PST."""
import pathlib
import struct
import subprocess
import sys
import tempfile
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


def cases(data):
    # MS-PST 2.2.2.7.7.3, Unicode BBT leaf pages.
    blocks = []
    for page in range(0, len(data), 512):
        if data[page + 496:page + 498] != b"\x80\x80" or data[page + 491]:
            continue
        for i in range(data[page + 488]):
            slot = page + 24 * i
            bid, ib, cb, refs = struct.unpack_from("<QQHH", data, slot)
            blocks.append((page, slot, ib, cb))
    page, slot, ib, _ = blocks[0]
    yield "BBTENTRY.cRef", mutate(data, page, 496, page + 500, slot + 18, 1)
    yield "AMap", mutate(data, 0x4400, 496, 0x4400 + 500, 0x4400 + (ib - 0x4400) // 512,
                         0x80 >> ((ib // 64) % 8))
    # The fixture's two normal rows are inline, after their two RowIndex records.
    first = 0x200024
    marker = struct.pack("<IIIII", first, 0, first + 32, 1, first)
    assert data.count(marker) == 1
    row = data.index(marker) + 16
    _, _, ib, cb = next(b for b in blocks if b[2] <= row < b[2] + b[3])
    checksum = ((ib + cb + 16 + 63) // 64) * 64 - 12
    yield "TC.row_id", mutate(data, ib, cb, checksum, row, 32)
    # Find the flags column in TCINFO, independent of its physical offset.
    flags = data.index(struct.pack("<I", 0x0E070003), ib, row)
    column = struct.unpack_from("<H", data, flags + 4)[0]
    yield "TC.message_flags", mutate(data, ib, cb, checksum, row + column, 1)
    size = data.index(struct.pack("<I", 0x0E080003), ib, row)
    column = struct.unpack_from("<H", data, size + 4)[0]
    yield "TC.message_size", mutate(data, ib, cb, checksum, row + column, 1)


with tempfile.TemporaryDirectory() as folder:
    path = pathlib.Path(folder) / "fixture.pst"
    subprocess.run([sys.argv[2], path, "--complete", "2"], check=True, stdout=subprocess.DEVNULL)
    data = path.read_bytes()
    subprocess.run([sys.argv[1], "--verify", path], check=True)
    errors = []
    for field, changed in cases(data):
        path.write_bytes(changed)
        result = subprocess.run([sys.argv[1], "--verify", path], capture_output=True, text=True)
        if result.returncode != 3 or field not in result.stdout + result.stderr:
            errors.append((field, result.returncode, result.stdout, result.stderr))
    assert not errors, errors
    # Independent SCANPST 16.0.20625.20206 repairs of the original fixture.
    assert data.count(struct.pack("<HHI", 0x0E20, 3, 12038)) == 2
    assert data.count(struct.pack("<HHI", 0x0E08, 3, 36630)) == 2
    assert data.count(bytes.fromhex("070e030011000000")) == 2  # read + mfHasAttach
    subprocess.run([sys.argv[2], path, "--varied", "70"], check=True, stdout=subprocess.DEVNULL)
    mixed = path.read_bytes()
    # 56 by-value attachments and 14 messages with stale mfHasAttach cleared.
    assert mixed.count(struct.pack("<HHI", 0x0E07, 3, 17)) == 56
    assert mixed.count(struct.pack("<HHI", 0x0E07, 3, 1)) == 14
    # A Boolean occupies one logical byte in the attachment size, four in the PC.
    assert struct.pack("<HHI", 0x0E20, 3, 3502) in mixed
    output = path.with_name("converted.pst")
    subprocess.run([sys.argv[1], path, output], check=True)
    subprocess.run([sys.argv[1], "--verify", output], check=True)
