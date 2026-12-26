"""Exercise the verification commands under -O with synthetic inputs only."""
import hashlib
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile


PROJECT = Path(__file__).resolve().parents[2]


def optimized(*args, failure=None):
    result = subprocess.run([sys.executable, '-O', *args], capture_output=True, timeout=45)
    if failure is None:
        result.check_returncode()
    elif result.returncode == 0 or failure not in result.stderr:
        raise RuntimeError((failure, result.returncode, result.stdout, result.stderr))


def catalogs(root):
    generator = root / 'scripts/generate_gui_strings.py'
    generator.parent.mkdir()
    shutil.copyfile(PROJECT / 'scripts/generate_gui_strings.py', generator)
    catalog = root / 'resources/gui/catalogs.json'
    catalog.parent.mkdir(parents=True)
    data = json.loads((PROJECT / 'resources/gui/catalogs.json').read_text(encoding='utf-8'))
    catalog.write_text(json.dumps(data), encoding='utf-8')
    optimized(generator)
    optimized(generator, '--check')
    header = catalog.with_name('strings.h')
    header.write_bytes(b'stale')
    optimized(generator, '--check', failure=b'Catalog output is stale')
    data['strings']['test_placeholder'] = ['{0}'] * (len(data['languages']) - 1) + ['{1}']
    catalog.write_text(json.dumps(data), encoding='utf-8')
    optimized(generator, failure=b'test_placeholder')
    if header.read_bytes() != b'stale':
        raise RuntimeError('Invalid catalog overwrote previous output')


def equivalence(root, worker, builder):
    source, reference = root / 'synthetic.ost', root / 'reference.pst'
    subprocess.run([builder, source, '--complete', '3'], check=True, capture_output=True, timeout=30)
    subprocess.run([worker, source, reference], check=True, capture_output=True, timeout=30)
    source_sha = hashlib.sha256(source.read_bytes()).hexdigest()
    reference_sha = hashlib.sha256(reference.read_bytes()).hexdigest()
    script = PROJECT / 'scripts/verify_gui_equivalence.py'

    def run(label, expected_source, authority, expected_authority, failure=None):
        output = root / label
        optimized(script, '--worker', worker, '--source', source, '--authority', authority,
                  '--source-sha256', expected_source, '--authority-sha256', expected_authority,
                  '--output', output, failure=failure)
        evidence = output / 'evidence.json'
        passed = evidence.exists() and json.loads(evidence.read_text(encoding='utf-8')).get('status') == 'PASS'
        if passed != (failure is None):
            raise RuntimeError(f'Unexpected evidence verdict for {label}')

    run('matching', source_sha, reference, reference_sha)
    run('source-mismatch', '0' * 64, reference, reference_sha, b'Frozen source hash mismatch')
    run('reference-mismatch', source_sha, reference, '0' * 64, b'Accepted authority hash mismatch')
    run('different-output', source_sha, source, source_sha, b'PST differs')


def scan_log(root):
    check = runpy.run_path(str(PROJECT / 'tests/tools/scanpst_attachments.py'))['check_first_scan']
    log = root / 'scan.log'
    prefix = 'Start Scanning\n  **Attempting to walk all folders\n'
    for encoding in ('utf-16le', 'ascii'):
        log.write_text(prefix + 'Finished Scanning\n', encoding=encoding)
        check(log)
        for diagnostic in ('!!Object has invalid NIDType', '??Deleting SDO',
                           'Failed to add row to the FLT, irow = 0, RowID = 200024'):
            log.write_text(prefix + '    ' + diagnostic + '\nFinished Scanning\n', encoding=encoding)
            try:
                check(log)
            except RuntimeError as error:
                if diagnostic not in str(error):
                    raise
            else:
                raise RuntimeError('SCANPST diagnostic was ignored')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='verification scripts ') as temp:
        catalogs(Path(temp))
        scan_log(Path(temp))
        equivalence(Path(temp), *sys.argv[1:])
