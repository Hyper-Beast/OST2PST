"""A single attachment row is local to its parent, even when IDs repeat."""
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib


def check(message, row="25", code=0):
    before = path.read_bytes()
    result = subprocess.run([sys.argv[1], path, "--attachment", message, row],
                            capture_output=True, text=True)
    assert result.returncode == code, result
    assert path.read_bytes() == before
    output = result.stdout + result.stderr
    for secret in ("private-name", "synthetic.bin", "row.bin", "application/pdf",
                   "Synthetic GUI item", "val=", "hash="):
        assert secret not in output, output
    return output


def crc(data):
    return zlib.crc32(data, 0xffffffff) ^ 0xffffffff


with tempfile.TemporaryDirectory() as folder:
    path = pathlib.Path(folder) / "private-name.pst"
    subprocess.run([sys.argv[2], path, "--complete", "1"], check=True, stdout=subprocess.DEVNULL)
    original = path.read_bytes()
    for row, text in (("200024", "Synthetic GUI item"), ("8082", "M7 synthetic corpus")):
        # Each value appears in both a PC and the corresponding parent table.
        marker = text.encode("utf-16le")
        assert original.count(marker) == 2
        for position in (None, original.index(marker), original.rindex(marker)):
            data = bytearray(original)
            if position is not None:
                data[position] ^= 1
            path.write_bytes(data)
            result = subprocess.run([sys.argv[1], path, row], capture_output=True,
                                    text=True, timeout=10)
            assert result.returncode == (0 if position is None else 3), result
            assert ("Check incomplete" in result.stdout) == (position is not None)
            assert path.read_bytes() == data

    subprocess.run([sys.argv[2], path, "--metadata", "8"], check=True, stdout=subprocess.DEVNULL)
    baseline = check("2000E4")
    assert "row=25 index=0" in baseline and "differences=0" in baseline, baseline
    assert "tag=370E001F" in baseline and "tag=7FFE000B" in baseline
    assert "payload=binary" in baseline and "payload=object" in check("200024")
    assert "payload=missing" in check("200064")
    assert "payload=empty" in check("200084")
    assert "row=25" in check("0x2000A4", "0x25")
    assert "incomplete" in check("2000E4", "45", 3)
    assert "incomplete" in check("2000E4", "not-hex", 1)
    # Change just one projection, retaining length and a valid Unicode block CRC.
    data = bytearray(path.read_bytes())
    marker = "application/pdf".encode("utf-16le")
    assert data.count(marker) == 2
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
    path.write_bytes(data)
    changed = check("2000E4")
    assert "differences=1" in changed, changed
    assert any("tag=370E001F" in line and "result=value" in line for line in changed.splitlines())
    assert "differences=0" in check("200024")

    # For a multi-block projection, shared external leaves alone do not
    # establish that the two subnodes refer to the same XBLOCK.
    if len(sys.argv) > 3:
        source = path.with_name("metadata.pst")
        subprocess.run([sys.argv[2], source, "--attachment-metadata", "18"],
                       check=True, stdout=subprocess.DEVNULL)
        path = path.with_name("converted.pst")
        subprocess.run([sys.argv[3], "--outlook-compatibility", source, path], check=True)
        for i in (7, 12, 17):
            output = check(f"{0x200024 + i * 32:X}")
            assert "pc_bytes=10000 tc_bytes=10000" in output, output
            assert "block=shared result=match" in output, output
