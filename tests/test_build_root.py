import importlib.util
import tempfile
from pathlib import Path

spec = importlib.util.spec_from_file_location('build_root', 'scripts/build_root.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
checks = 0

def refused(action, path):
    global checks
    try:
        module.operate(action, str(path))
    except ValueError:
        checks += 1
    else:
        raise AssertionError(f'accepted unsafe {action}: {path}')

with tempfile.TemporaryDirectory(prefix='thermal-ts0-root-tests-') as temp:
    parent = Path(temp).resolve()
    root = parent / 'owned'
    module.operate('prepare', str(root))
    module.operate('prepare', str(root))
    module.operate('version', str(root))
    sentinel = root / 'keep.txt'
    sentinel.write_text('user data')
    refused('clean', root)
    assert sentinel.read_text() == 'user data'
    sentinel.unlink()
    alias = parent / 'alias'
    alias.symlink_to(root, target_is_directory=True)
    refused('clean', alias)
    link = root / 'bin'
    link.symlink_to(parent, target_is_directory=True)
    refused('prepare', root)
    link.unlink()
    module.operate('clean', str(root))
    assert not root.exists()
    refused('clean', root)
    unowned = parent / 'unowned'
    unowned.mkdir()
    (unowned / 'keep').write_text('preserve')
    refused('prepare', unowned)
    refused('clean', unowned)
    refused('clean', module.SOURCE)
    refused('prepare', module.SOURCE / 'src')
print(f'PASS build roots: ownership/version/cleanup success + {checks} refusals')
