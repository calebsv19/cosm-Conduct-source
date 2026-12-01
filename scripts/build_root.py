"""Own only a dedicated generated root; never recursively remove arbitrary trees."""
import json
import re
import sys
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1]
MARKER = '.thermal_sim_build.json'
SOURCES = ('src/assembly/control_profile', 'src/inspection/report_attachment', 'src/assembly/study','src/assembly/heated','tests/thin_wall_driver','tests/test_json_exact','src/assembly/json_exact','src/assembly/cycle','src/assembly/handoff','cJSON','src/assembly/cli','src/assembly/scenario','src/assembly/session','src/assembly/persistence','src/assembly/command','src/assembly/transport','src/workbench/session','tests/test_workbench','src/experiment/participant', 'src/experiment/checkpoint', 'src/experiment/store', 'src/experiment/durable', 'core_sim_time', 'core_sim_schedule', 'core_sim_exchange', 'tests/test_participant', 'tests/test_durable_fault', 'src/main', 'src/app/commands', 'src/app/lifecycle',
           'src/runtime/runtime', 'src/app/experiment', 'src/app/rod_experiment', 'src/app/material_experiment', 'core_thermal_material', 'core_thermal_material_rod', 'core_thermal_rod', 'core_thermal', 'tests/test_lifecycle')
FILES = {'tests/thin_wall_driver','tests/thin_wall_driver.d','tests/test_json_exact','bin/thermal_assembly_agent','bin/inert_workbench','generated/coupled_identity.json','tests/test_workbench','bin/inert_proof','bin/inert_proof_sanitize','tests/physics_face','tests/physics_face_support','generated/inert_source_identity.json',MARKER, 'generated/thermal_sim_engine.h', 'generated/thermal_semantic_identity.json','generated/thermal_sim_version.h', 'bin/thermal_sim',
         'tests/test_lifecycle','tests/test_participant','tests/test_durable_fault'} | {f'obj/{s}.{ext}' for s in SOURCES for ext in ('o', 'd')}
DIRS = {str(p) for f in FILES for p in Path(f).parents if str(p) != '.'}


def operate(action, raw):
    path = Path(raw).absolute()
    # Reject aliases and source/ancestor roots before writing anything.
    if any(p.is_symlink() for p in (path, *path.parents)):
        raise ValueError('symlink build paths are unsupported; use a physical path')
    path = path.resolve()
    if path == SOURCE or path in SOURCE.parents or path == Path.home():
        raise ValueError('unsafe build root')
    if SOURCE in path.parents and not (SOURCE / 'build') in path.parents:
        raise ValueError('in-source output must be below build/')
    marker = path / MARKER
    identity = {'source': str(SOURCE), 'build': str(path), 'schema': 1}
    if marker.is_symlink():
        raise ValueError('symlink ownership marker')
    if marker.exists():
        if json.loads(marker.read_text()) != identity:
            raise ValueError('foreign build root')
    elif action == 'prepare' and (not path.exists() or not any(path.iterdir())):
        path.mkdir(parents=True, exist_ok=True)
        marker.write_text(json.dumps(identity) + '\n')
    else:
        raise ValueError('unowned build root')
    # Unknown files or links cause refusal before any cleanup or build mutation.
    entries = list(path.rglob('*'))
    for entry in entries:
        relative = str(entry.relative_to(path))
        if entry.is_symlink() or (entry.is_dir() and relative not in DIRS) or (
                not entry.is_dir() and (not entry.is_file() or relative not in FILES)):
            raise ValueError(f'unexpected build content: {relative}')
    if action == 'clean':
        for entry in entries:
            if entry.is_file() and entry != marker:
                entry.unlink()
        for entry in sorted(entries, key=lambda p: len(p.parts), reverse=True):
            if entry.is_dir():
                entry.rmdir()
        marker.unlink()
        path.rmdir()
    elif action == 'version':
        version = (SOURCE / 'VERSION').read_text().strip()
        if not re.fullmatch(r'\d+\.\d+\.\d+', version):
            raise ValueError('invalid VERSION')
        target = path / 'generated/thermal_sim_version.h'
        target.parent.mkdir(exist_ok=True)
        target.write_text(f'#define THERMAL_SIM_VERSION_TEXT "{version}"\n')
    elif action != 'prepare':
        raise ValueError('unknown operation')


if __name__ == '__main__':
    try:
        if len(sys.argv) != 3:
            raise ValueError('usage: build_root.py prepare|version|clean BUILD_DIR')
        operate(sys.argv[1], sys.argv[2])
    except (OSError, ValueError) as error:
        sys.exit(f'build root refused: {error}')
