"""One source-input identity for the CLI and visual coupled runner."""
import hashlib,json
from prepare_dependencies import THERMAL_CORE
from pathlib import Path

def selected(root, workspace):
    physics=workspace/'kinetic';shared=workspace/'shared'
    gas=[physics/'src/tools/physics_sim_heated_face.c']+[physics/f'src/app/{name}.c' for name in ('cfd_open_atmosphere3d','cfd_open_atmosphere3d_box','cfd_open_atmosphere3d_box_preconditioner','cfd_open_atmosphere3d_lateral','cfd_passive3d','cfd_cartesian3d','cfd_sparse_mg','cfd_memory')]
    # Older pinned PhysicsSim sources predate the separate wind and weather modules.
    for name in ("wind", "vent", "vent_pressure", "vent_balance", "weather"):
        module = physics / f"src/app/cfd_open_atmosphere3d_{name}.c"
        if module.is_file():
            gas.append(module)
    host=[root/f'src/coupling/{name}.c' for name in ('inert','runner','result')]
    numerical=list((THERMAL_CORE/'src').glob('*.c'))+[shared/f'core/core_sim/src/{name}.c' for name in ('core_sim_time','core_sim_schedule','core_sim_exchange')]+[root/'src/experiment/participant.c']
    headers=[p for folder in [physics/'include/app',physics/'src/tools',THERMAL_CORE/'include',shared/'core/core_sim/include',root/'include/thermal_sim',root/'src/coupling'] for p in folder.glob('*.h')]
    headers += sorted((physics/"src/app").glob("cfd_open_atmosphere3d_*.inc"))
    scalar_header = physics / "src/app/cfd_scalar_edge_candidate.h"
    if scalar_header.is_file():
        headers.append(scalar_header)
    files=gas+host+numerical+headers+[physics/'VERSION',THERMAL_CORE/'VERSION',shared/'core/core_sim/VERSION']
    inputs={str(p.resolve()):hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(set(files))}
    identity=hashlib.sha256(json.dumps(inputs,sort_keys=True).encode()).hexdigest()
    return gas,host,headers,inputs,identity
