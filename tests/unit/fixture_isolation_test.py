"""Concurrent test processes must not replace a neighbour's temporary files."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


with tempfile.TemporaryDirectory(prefix='shared test temp ') as temp:
    root = Path(temp)
    env = dict(os.environ, TMP=temp, TEMP=temp, TMPDIR=temp)
    files = {root / 'ost2pst_sha256_test.bin', root / 'ost2pst_value_spool_lifetime.tmp'}
    for path in files:
        path.write_bytes(b'neighbour')
    for binary in sys.argv[1:]:
        with subprocess.Popen([binary], env=env) as first:
            subprocess.run([binary], env=env, check=True, timeout=30)
            if first.wait(timeout=30) != 0:
                raise RuntimeError(f'Concurrent fixture creation failed in {Path(binary).name}')
    if set(root.iterdir()) != files or any(path.read_bytes() != b'neighbour' for path in files):
        raise RuntimeError("A fixture leaked files or modified a neighbour's data")
