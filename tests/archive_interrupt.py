"""Process death with an active journal, during assembly and on either side of rename."""
from pathlib import Path
import sys
import subprocess
import tempfile
import json
import shutil

exe, builder = sys.argv[1:]
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    src = root / 'fixture.pst'
    subprocess.run([builder,src,'--complete','3'],check=True)
    original = src.read_bytes()
    def run(dst, action, expected=0, binary=exe):
        result = subprocess.run([binary,src,dst,action],timeout=30,stdout=subprocess.PIPE)
        assert result.returncode == expected, (action,result.returncode)
        assert not list(root.glob('scratch-pages-*.tmp'))
        return result.stdout
    baseline = root / 'baseline.pst'
    run(baseline,'normal')
    other = root / 'different.exe'
    shutil.copyfile(exe,other)
    with other.open('ab') as file:
        file.write(b'different build')
    for phase in ('item','write','publish','published'):
        dst = root / (phase+'.pst')
        run(dst,phase,37)
        assert dst.exists() == (phase=='published')
        stamp = dst.stat().st_mtime_ns if dst.exists() else None
        run(dst,'changed',1)
        run(dst,'resume',1,other)
        size = run(dst,'measure')
        assert dst.exists() == (phase=='published'), phase
        assert not Path(str(dst)+'.report.json').exists()
        assert not Path(str(dst)+'.items.jsonl').exists()
        assert int(size) == baseline.stat().st_size
        run(dst,'resume')
        assert dst.read_bytes()==baseline.read_bytes()
        assert Path(str(dst)+'.items.jsonl').read_bytes()==Path(str(baseline)+'.items.jsonl').read_bytes()
        if stamp:
            assert dst.stat().st_mtime_ns==stamp
        assert json.loads(Path(str(dst)+'.report.json').read_bytes())['terminal']==3
        run(dst,'resume')
        assert src.read_bytes()==original
    assert int(run(baseline,'measure')) == baseline.stat().st_size
    dst = root / 'foreign.pst'
    run(dst,'published',37)
    dst.rename(root / 'saved.pst')
    dst.write_bytes(b'other file')
    run(dst,'resume',1)
    assert dst.read_bytes()==b'other file'
    # Different message NIDs are normal. Different recipient EntryIDs are content.
    src = root / 'duplicate.pst'
    subprocess.run([builder,src,'--archive-duplicate','3'],check=True)
    run(root/'unused.pst','duplicate')
