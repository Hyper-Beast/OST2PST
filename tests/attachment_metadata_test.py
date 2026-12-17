"""Synthetic attachment projections, including a CRC-valid row-only MIME type."""
import json
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib


def crc(data):
    return zlib.crc32(data, 0xffffffff) ^ 0xffffffff


def without_pc_mime(original):
    # Rename the last PC tag, leaving the column, data and measured sizes intact.
    # MS-PST 2.3.3.3 PC records store the id first, unlike a TC column tag.
    data = bytearray(original)
    marker = struct.pack("<HH", 0x370E, 0x001F)
    assert data.count(marker) == 1
    pos = data.index(marker)
    for page in range(0, len(data), 512):
        if data[page + 496:page + 498] != b"\x80\x80" or data[page + 491]:
            continue
        for i in range(data[page + 488]):
            _, ib, cb = struct.unpack_from("<QQH", data, page + 24 * i)
            if ib <= pos < ib + cb:
                checksum = ((ib + cb + 16 + 63) // 64) * 64 - 12
                assert struct.unpack_from("<I", data, checksum)[0] == crc(data[ib:ib + cb])
                data[pos] ^= 1
                struct.pack_into("<I", data, checksum, crc(data[ib:ib + cb]))
                return data
    raise AssertionError("PC block missing")


with tempfile.TemporaryDirectory() as folder:
    path = pathlib.Path(folder) / "fixture.pst"
    output = path.with_name("converted.pst")
    pdf = "application/pdf".encode("utf-16le")
    subprocess.run([sys.argv[2], path, "--attachment-metadata", "1"], check=True,
                   stdout=subprocess.DEVNULL)
    original = path.read_bytes()
    assert original.count(pdf) == 2, "preserve the row-only MIME type in the object too"
    path.write_bytes(without_pc_mime(original))
    result = subprocess.run([sys.argv[1], "--verify", path], capture_output=True, text=True)
    assert result.returncode == 3 and "attachment.row_metadata" in result.stdout, result
    subprocess.run([sys.argv[1], path, output], check=True)
    subprocess.run([sys.argv[1], "--verify", output], check=True)
    # The renamed 0x370F property is kept alongside the two MIME copies.
    assert output.read_bytes().count(pdf) == 3

    subprocess.run([sys.argv[2], path, "--attachment-metadata", "19"], check=True,
                   stdout=subprocess.DEVNULL)
    combined = path.with_name("combined.pst")
    flags = ["--outlook-compatibility"] if sys.argv[3] == "1" else []
    subprocess.run([sys.argv[1], *flags, path, combined], check=True)
    report = json.loads(pathlib.Path(str(combined) + ".report.json").read_text())
    assert report["outlook_compatibility"] is bool(flags)
    for action in ("--verify", "--dry-run", "--empty"):
        result = subprocess.run([sys.argv[1], "--outlook-compatibility", action, path],
                                capture_output=True, text=True)
        assert result.returncode != 0 and "full" in result.stderr, result
    subprocess.run([sys.argv[1], "--verify", combined], check=True)
    data = combined.read_bytes()
    assert ("X" * 911 + "Y").encode("utf-16le") in data
    assert data.count(pdf) == data.count("image/png".encode("utf-16le")) == 2
    assert "stale".encode("utf-16le") not in data
    for i in range(3, 18):
        length = (1023, 1024, 1790, 1791, 5000)[(i - 3) % 5]
        marker = (chr(65 + i) * min(4088, length)).encode("utf-16le")
        shared = length > 1790 or (sys.argv[3] == "1" and length >= 1024)
        assert data.count(marker) == (1 if shared else 2), (i, length, data.count(marker))
