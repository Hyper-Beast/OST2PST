import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

p=argparse.ArgumentParser()
p.add_argument('--native-test',required=True)
p.add_argument('--worker',required=True)
p.add_argument('--failure-worker',required=True)
p.add_argument('--fixture-builder',required=True)
p.add_argument('--evidence',required=True)
a=p.parse_args()
with tempfile.TemporaryDirectory(prefix='ost2pst native 日本語 ') as td:
    root=Path(td)
    # The production app is the only file in its portable folder; test tools live elsewhere.
    packaged=root/'原生 GUI package'
    packaged.mkdir()
    test=root/'native-test.exe'
    shutil.copy2(a.native_test,test)
    worker=packaged/'Renamed Converter.exe'
    shutil.copy2(a.worker,worker)
    failure_worker=root/'failure-worker.exe'
    shutil.copy2(a.failure_worker,failure_worker)
    sources=[]
    for name,args in [('完整 한국어 français.ost',['--complete','3']),('incomplete.ost',['--incomplete','3']),('long.ost',['--complete','700'])]:
        path=root/name
        subprocess.run([a.fixture_builder,str(path),*args],capture_output=True,check=True,timeout=60)
        sources.append(path)
    evidence=Path(a.evidence)/str(__import__('time').time_ns())
    # Exercise the production entry point both ways from an unrelated working directory.
    help_result=subprocess.run([worker,'--help'],cwd=root,capture_output=True,check=True,timeout=10)
    assert b'--resume' in help_result.stdout
    with subprocess.Popen([worker],cwd=root,creationflags=subprocess.CREATE_NO_WINDOW) as app:
        try:
            subprocess.run([str(test),str(worker),str(failure_worker),*map(str,sources),str(evidence),
                            str(app.pid)],cwd=root,check=True,timeout=240)
            assert app.wait(timeout=10)==0
        finally:
            if app.poll() is None:
                app.kill()
    subprocess.run([worker,'--verify',evidence/'standalone.pst'],cwd=root,capture_output=True,check=True,timeout=30)
    assert list(packaged.iterdir()) == [worker]
    print('Native evidence:',evidence)
