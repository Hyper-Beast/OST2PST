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
    def run(dst, action, expected=0, binary=exe, extra=()):
        result = subprocess.run([binary,src,dst,action,*extra],timeout=30,stdout=subprocess.PIPE)
        assert result.returncode == expected, (action,result.returncode)
        assert not list(root.glob('scratch-pages-*.tmp'))
        return result.stdout
    baseline = root / 'baseline.pst'
    run(baseline,'normal')
    other = root / 'different.exe'
    shutil.copyfile(exe,other)
    # An instrumented executable loads the MSVC sanitizer runtime beside it.
    # Preserve that dependency when testing a mismatched converter identity.
    runtime = Path(exe).with_name('clang_rt.asan_dynamic-x86_64.dll')
    if runtime.is_file():
        shutil.copyfile(runtime, root / runtime.name)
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
    def rows(dst, kind):
        records = Path(str(dst)+'.items.jsonl').read_bytes().splitlines()
        return [r for r in map(json.loads, records) if r['kind'] == kind]
    split = root/'split.pst'
    run(split,'split')
    source, = rows(split,'source')
    assert (source['written'],source['excluded'],source['other_volumes']) == (2,0,1)
    # A selection that refers to a nonexistent message in another volume must
    # not publish this volume with a wrapped "excluded" count.
    for action in ('other-invalid','other-sparse','mismatch'):
        dst = root/(action+'.pst')
        run(dst,action,1)
        assert not list(root.glob(dst.name+'*')), action
    for action in ('retain-first','retain-later'):
        dst = root/(action+'.pst')
        run(dst,action)
        source, = rows(dst,'source')
        assert (source['written'],source['excluded'],source['duplicates']) == (2,0,1)
        duplicate, = rows(dst,'duplicate')
        assert (duplicate['retained_nid'] < duplicate['nid']) == (action == 'retain-first')
        assert any(m['nid'] == duplicate['retained_nid'] and m['output'] == duplicate['output']
                   for m in rows(dst,'item_map'))
    second = root/'second.pst'
    subprocess.run([builder,second,'--archive-duplicate','4'],check=True)
    for action in ('retain-other','combine'):
        dst = root/(action+'.pst')
        run(dst,action,extra=[second])
        first, later = rows(dst,'source')
        assert first['sha256'] != later['sha256']
        assert (first['written'],first['duplicates'],later['written']) == (2,1,4)
        duplicate, = rows(dst,'duplicate')
        assert duplicate['source'] == 0 and duplicate['retained_source'] == 1
        items = rows(dst,'item_map')
        assert len({m['output'] for m in items}) == 6
        assert any(m['source'] == 1 and m['nid'] == duplicate['retained_nid'] and
                   m['output'] == duplicate['output'] for m in items)
        folders = rows(dst,'folder_map')
        outputs = [{m['output'] for m in folders if m['source'] == s} for s in (0,1)]
        assert outputs[0] and outputs[1]
        if action == 'combine':
            assert outputs[0] == outputs[1]
        else:
            assert outputs[0].isdisjoint(outputs[1])
    damaged = bytearray(src.read_bytes())
    damaged[damaged.index(b'Z'*64)] ^= 1
    src.write_bytes(damaged)
    dst = root/'damaged.pst'
    run(dst,'damaged',3)
    source, = rows(dst,'source')
    assert (source['written'],source['failed']) == (2,1)
