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


def cases(data):
    blocks = leaf_blocks(data)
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

    # SCANPST 16.0.20625.20206 restored the missing container class in the parent
    # row and counted each embedded message once, excluding its 8-byte descriptor.
    subprocess.run([sys.argv[2], path, "--metadata", "8"], check=True, stdout=subprocess.DEVNULL)
    metadata = path.read_bytes()
    container = "IPF.Note".encode("utf-16le")
    source_key = bytes([0x11, 0x22, 0x33, 0x44, 0x55, 0x66])
    change_num = bytes([0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08])
    predecessor = bytes([0xAA, 0xBB, 0xCC, 0xDD])
    assert metadata.count(container) == 2
    assert metadata.count(source_key) == 2
    assert metadata.count(change_num) == 2
    assert metadata.count(predecessor) == 2
    assert metadata.count("row.bin".encode("utf-16le")) == 2
    assert "different.bin".encode("utf-16le") not in metadata
    assert metadata.count("application/pdf".encode("utf-16le")) == 2
    assert "text/plain".encode("utf-16le") not in metadata
    for size in (24394 + 38, 36630 + 38):
        assert struct.pack("<HHI", 0x0E20, 3, size) in metadata
    assert metadata.count(struct.pack("<HHI", 0x0E20, 3, 38)) == 2
    # Both the nested message with a payload and the message missing its
    # original size now have a measured PC size.
    assert metadata.count(struct.pack("<HHI", 0x0E08, 3, 36630)) == 2
    subprocess.run([sys.argv[1], "--verify", path], check=True)
    for marker in (container, source_key, predecessor):
        for at in (metadata.index(marker), metadata.rindex(marker)):
            _, _, ib, cb = next(b for b in leaf_blocks(metadata) if b[2] <= at < b[2] + b[3])
            checksum = ((ib + cb + 16 + 63) // 64) * 64 - 12
            path.write_bytes(mutate(metadata, ib, cb, checksum, at, 1))
            result = subprocess.run([sys.argv[1], "--verify", path], capture_output=True, text=True)
            assert result.returncode == 3 and "TC.hierarchy_property" in result.stdout, result
    path.write_bytes(metadata)
    converted = path.with_name("metadata.pst")
    subprocess.run([sys.argv[1], path, converted], check=True)
    converted_bytes = converted.read_bytes()
    assert converted_bytes.count(container) == 2
    assert converted_bytes.count(source_key) == 2
    assert converted_bytes.count(change_num) == 2
    assert converted_bytes.count(predecessor) == 2
    assert converted_bytes.count("application/pdf".encode("utf-16le")) == 2
    assert "text/plain".encode("utf-16le") not in converted_bytes
    subprocess.run([sys.argv[1], "--verify", converted], check=True)

    # Compare the entire folder name, including the code unit after the first 1023.
    subprocess.run([sys.argv[2], path, "--long-folder", "8"], check=True, stdout=subprocess.DEVNULL)
    long_name = ("f" * 1023 + "Z").encode("utf-16le")
    long_output = path.with_name("long-folder.pst")
    subprocess.run([sys.argv[1], path, long_output], check=True)
    named = long_output.read_bytes()
    assert named.count(long_name) == 2
    subprocess.run([sys.argv[1], "--verify", long_output], check=True)
    for at in (named.index(long_name), named.rindex(long_name)):
        position = at + len(long_name) - 2
        _, _, ib, cb = next(b for b in leaf_blocks(named) if b[2] <= position < b[2] + b[3])
        checksum = ((ib + cb + 16 + 63) // 64) * 64 - 12
        path.write_bytes(mutate(named, ib, cb, checksum, position, 1))
        result = subprocess.run([sys.argv[1], "--verify", path], capture_output=True, text=True)
        assert result.returncode == 3 and "TC.hierarchy_property" in result.stdout, result

    # Keep the full subject in the PC and contents row, including large values.
    subprocess.run([sys.argv[2], path, "--metadata", "10"], check=True, stdout=subprocess.DEVNULL)
    assert path.read_bytes().count(("x" * 1024).encode("utf-16le")) >= 2
    subprocess.run([sys.argv[1], "--verify", path], check=True)

    # Exercise both heap-backed and subnode-backed conversation indexes. The
    # fixture builder emits independent blocks, before staged block sharing.
    subprocess.run([sys.argv[2], path, "--conversation", "9"], check=True,
                   stdout=subprocess.DEVNULL)
    original = path.read_bytes()
    subprocess.run([sys.argv[1], "--verify", path], check=True)
    output = path.with_name("conversation.pst")
    subprocess.run([sys.argv[1], path, output], check=True)
    subprocess.run([sys.argv[1], "--verify", output], check=True)
    converted = output.read_bytes()
    experimental = path.with_name("conversation-compat.pst")
    subprocess.run([sys.argv[1], "--outlook-compatibility", path, experimental], check=True)
    subprocess.run([sys.argv[1], "--verify", experimental], check=True)
    compatible = experimental.read_bytes()
    blocks = leaf_blocks(original)
    for i, size in enumerate((22, 2042, 2047, 2052, 2712, 2712, 22, 3577, 3582)):
        index = bytearray([1, 1, 0xdb, *range(i + 3, i + 22)])
        for j in range(22, size, 5):
            index.extend([0, 0, j >> 8, j & 255, (j * 19) & 255])
        assert original.count(index) == 2 and index in converted
        assert compatible.count(index) == (1 if size >= 2048 else 2), (i, size)
        if 2048 <= size <= 3580:
            assert converted.count(index) == 2
        if i not in (2, 5, 8):
            continue
        # Swap a bit in either copy while preserving the external block CRC.
        for at in (original.index(index), original.rindex(index)):
            _, _, ib, cb = next(b for b in blocks if b[2] <= at < b[2] + b[3])
            checksum = ((ib + cb + 16 + 63) // 64) * 64 - 12
            path.write_bytes(mutate(original, ib, cb, checksum, at + size - 1, 1))
            result = subprocess.run([sys.argv[1], "--verify", path], capture_output=True, text=True)
            assert result.returncode == 3 and "TC.conversation_index" in result.stdout, result
