"""Verify Conduct's declared dependency files and materialize its public inputs."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import tarfile
import tempfile

SOURCE = Path(__file__).resolve().parents[1]
METADATA = json.loads((SOURCE / 'SOURCE.json').read_text())
THERMAL_CORE = SOURCE / 'third_party/core_thermal'
PUBLIC_INPUTS = {'fabric': 'shared', 'kinetic': 'kinetic'}


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def verify_files(root, expected):
    paths = {}
    for path in root.rglob('*'):
        if path.is_symlink() or not (path.is_dir() or path.is_file()):
            raise ValueError(f'Unexpected dependency entry: {path}')
        if path.is_file():
            paths[path.relative_to(root).as_posix()] = sha256(path.read_bytes())
    if paths != expected:
        differences = sorted(name for name in paths.keys() | expected.keys()
                             if paths.get(name) != expected.get(name))
        raise ValueError(f'Dependency files differ in {root}: {", ".join(differences[:8])}')


def verify_public(root, require_kinetic=True):
    names = PUBLIC_INPUTS if require_kinetic else ('fabric',)
    for name in names:
        verify_files(root / PUBLIC_INPUTS[name], METADATA['dependencies'][name]['files'])


def verify_thermal_core():
    manifest_bytes = (THERMAL_CORE / 'MANIFEST.json').read_bytes()
    manifest_digest = METADATA['thermal_core_manifest_sha256']
    if sha256(manifest_bytes) != manifest_digest:
        raise ValueError('The bundled thermal-core manifest differs from SOURCE.json')
    manifest = json.loads(manifest_bytes)
    verify_files(THERMAL_CORE, {**manifest['files'], **manifest['legal_files'],
                                'MANIFEST.json': manifest_digest})


def materialize(archive, output, metadata):
    expected = metadata['files']
    seen = set()
    with tarfile.open(archive, mode='r|gz') as source:
        for member in source:
            prefix, _, name = member.name.partition('/')
            if name not in expected:
                continue
            if not prefix.endswith('-' + metadata['commit']) or name in seen or not member.isfile():
                raise ValueError(f'Unexpected pinned archive entry: {member.name}')
            if PurePosixPath(name).is_absolute() or '..' in PurePosixPath(name).parts:
                raise ValueError(f'Invalid dependency path: {name}')
            with source.extractfile(member) as stream:
                data = stream.read()
            if sha256(data) != expected[name]:
                raise ValueError(f'Dependency digest mismatch: {name}')
            target = output / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            seen.add(name)
    if seen != expected.keys():
        raise ValueError(f'Missing pinned files: {", ".join(sorted(expected.keys() - seen)[:8])}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--fabric', type=Path)
    parser.add_argument('--kinetic', type=Path)
    parser.add_argument('--verify', action='store_true')
    args = parser.parse_args()
    output = args.output.absolute()
    try:
        verify_thermal_core()
        if args.verify:
            verify_public(output, require_kinetic=False)
        else:
            if not args.fabric or not args.kinetic:
                parser.error('provide --fabric and --kinetic source archives')
            if output.exists() or output.is_symlink() or output != output.resolve():
                raise ValueError('Choose a new physical dependency directory')
            output.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(prefix='.conduct-deps-', dir=output.parent) as temporary:
                staging = Path(temporary) / 'inputs'
                for name, folder in PUBLIC_INPUTS.items():
                    materialize(getattr(args, name), staging / folder, METADATA['dependencies'][name])
                verify_public(staging)
                staging.rename(output)
    except (OSError, ValueError, tarfile.TarError) as error:
        parser.exit(1, f'Conduct dependency verification failed: {error}\n')


if __name__ == '__main__':
    main()
