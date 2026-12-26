"""Read-only content comparison must reject extra messages and identical physical damage."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

from pst_fixture_tools import change_block_field


compare, builder, converter = map(lambda path: Path(path).resolve(), sys.argv[1:4])


class MappedContent(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=Path.cwd())
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source = self.root / 'source.pst'
        self.target = self.root / 'target.pst'

    def convert(self, count):
        subprocess.run([builder, self.source, '--complete', str(count)], check=True,
                       capture_output=True, timeout=15)
        subprocess.run([converter, self.source, self.target], check=True,
                       capture_output=True, timeout=15)
        self.check_comparison(0, b'COMPLETE')

    def check_comparison(self, code, message):
        before = (self.source.read_bytes(), self.target.read_bytes())
        result = subprocess.run([compare, self.source, self.target, self.root],
                                capture_output=True, timeout=15)
        self.assertEqual(result.returncode, code, result.stdout + result.stderr)
        self.assertIn(message, result.stdout + result.stderr)
        self.assertEqual(b'COMPLETE' in result.stdout, code == 0)
        self.assertEqual(before, (self.source.read_bytes(), self.target.read_bytes()))

    def test_extra_message(self):
        self.convert(3)
        subprocess.run([builder, self.source, '--complete', '2'], check=True,
                       capture_output=True, timeout=15)
        self.check_comparison(3, b'item population')

    def test_same_bad_bytes(self):
        self.convert(1)
        for path in (self.source, self.target):
            damaged = bytearray(path.read_bytes())
            damaged[damaged.index(b'Z' * 64)] ^= 1
            path.write_bytes(damaged)
        self.check_comparison(3, b'BLOCKTRAILER.dwCRC')

    def test_regenerated_ole_size(self):
        subprocess.run([builder, self.source, '--ole-attachment', '3'], check=True,
                       capture_output=True, timeout=15)
        size = struct.pack('<HHI', 0x0E20, 3, 12038)
        self.source.write_bytes(change_block_field(self.source.read_bytes(), size, 4, 1))
        subprocess.run([converter, self.source, self.target], check=True,
                       capture_output=True, timeout=15)
        # Correcting a stale source size must pass. Reintroducing it in the
        # target must fail even when the two PCs have identical size values.
        self.check_comparison(0, b'COMPLETE')
        self.target.write_bytes(change_block_field(self.target.read_bytes(), size, 4, 1))
        self.check_comparison(3, b'attachment metadata')


if __name__ == '__main__':
    unittest.main(argv=[__file__])
