"""Create the GitHub Release ZIP with the standalone executable, documentation and licenses."""
import argparse
import hashlib
from pathlib import Path
import shutil
import zipfile


ROOT = Path(__file__).resolve().parents[1]
RELEASE_DOCUMENTS = (
    'README.md', 'PRIVACY.md', 'DEVELOPMENT.md', 'AGENT.md',
    'LICENSE', 'THIRD_PARTY_NOTICES.txt',
    'licenses/COPYING.txt', 'licenses/COPYING.LESSER.txt',
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True, help='New portable output directory')
    args = parser.parse_args()
    build, output = args.build_dir.resolve(), args.output.resolve()
    archive = Path(str(output) + '.zip')
    cache = (build / 'CMakeCache.txt').read_text(encoding='utf-8').splitlines()
    for key in ('OST2PST_STATIC_RUNTIME:BOOL=ON', 'OST2PST_BUILD_GUI:BOOL=ON'):
        if key not in cache:
            parser.error('Missing CMake option: ' + key)
    files = {'OST2PST.exe': build / 'Release' / 'ost2pst.exe'}
    files.update((name, ROOT / name) for name in RELEASE_DOCUMENTS)
    for source in files.values():
        if not source.is_file():
            parser.error(f'Missing release file: {source}')
    if output.exists() or archive.exists():
        parser.error(f'Refusing to overwrite {output} or {archive}')
    output.mkdir(parents=True)
    with zipfile.ZipFile(archive, 'x', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, source in files.items():
            target = output / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
            z.write(target, name)
    for artifact in (output / 'OST2PST.exe', archive):
        print(f'{artifact}: SHA-256 {hashlib.sha256(artifact.read_bytes()).hexdigest()}')


if __name__ == '__main__':
    main()
