"""Deterministic numerical/host source + toolchain/flag identity; not authentication."""
import hashlib,json,os,shlex,subprocess,sys
from pathlib import Path
root=Path(__file__).resolve().parents[1]
build=Path(sys.argv[1]);shared=Path(sys.argv[2]).resolve();thermal=Path(sys.argv[3]).resolve()
# Presentation and test files belong to build provenance, not physical restart identity.
baseline=json.loads((root/'config/semantic_engine_baseline.json').read_text())
files=[]
for folder in ['src/app','src/runtime','src/experiment','src/workbench','src/assembly','src/coupling','include']:
    files += [p for p in (root/folder).rglob('*') if p.suffix in ('.c','.h')]
files += [root/'src/main.c',root/'VERSION']+[root/'tools'/name for name in ('esp_import.py','electrical_identity.py','heated_study.py','heated_member.py','electrical_heat.py')]
for folder in ['core/core_thermal','core/core_sim']:
    # Only admitted runtime modules, matching the linked owner.
    names=['core_sim_time','core_sim_schedule','core_sim_exchange'] if folder.endswith('core_sim') else None
    core = thermal if names is None else shared / folder
    for part,suffix in [('src','.c'),('include','.h')]:
        files += [p for p in (core/part).glob('*'+suffix) if names is None or p.stem in names]
    files.append(core/'VERSION')
files += [shared/'shape/external/cjson/cJSON.c',shared/'shape/external/cjson/cJSON.h']
def logical_path(path):
    if path.is_relative_to(thermal):
        return 'shared/core/core_thermal/' + path.relative_to(thermal).as_posix()
    if path.is_relative_to(shared):
        return 'shared/' + path.relative_to(shared).as_posix()
    return path.relative_to(root).as_posix()

inputs={logical_path(p):hashlib.sha256(p.read_bytes()).hexdigest() for p in files}
# These reviewed publication-only revisions have identical restart semantics.
semantic_inputs = inputs.copy()
publication_only = {
    "src/assembly/assembly.h": ("f2a193bea5811a0401bd7bece57d0e1c95493ddd88723c9d81de1abcbcbae9fa",
        "e46ace70244454914591b781182516d874a23a3f79e0fb22f8edfc0cb1f5c322"),
    "src/assembly/persistence.c": ("35fbdb70a5047ffcaf518b0f7345d09f800efd2fcc42cafbabd24d49dbcd6185",
        "a89ff020e91c4f190af560d242c24cf22a3f1e5e076f93a91ad7fbb680f4bc96"),
    "src/assembly/command.c": ("fac3a7a396b5713c8698fa4da8c4625c36fa7f8bef50ccdadf064bb1e843aceb",
        "0ac7f2affeb424491f64d3459eda6ac71b708ae9f191d0dd3c75f67126ff72a4"),
}
for name, (qualified, previous) in publication_only.items():
    if inputs.get(name) == qualified:
        semantic_inputs[name] = previous

digest=hashlib.sha256(json.dumps(semantic_inputs,sort_keys=True).encode())
cc=shlex.split(os.environ.get('THERMAL_ID_CC','cc'))
version=subprocess.run(cc+['--version'],capture_output=True,check=True).stdout
flags={name:os.environ.get('THERMAL_ID_'+name,'').replace(str(build),'<BUILD_DIR>') for name in ('CPPFLAGS','CFLAGS','LDFLAGS','LDLIBS')}
digest.update(version+json.dumps(flags,sort_keys=True).encode())
target=build/'generated/thermal_sim_engine.h'
target.parent.mkdir(exist_ok=True)
toolchain=hashlib.sha256(version+json.dumps(flags,sort_keys=True).encode()).hexdigest()
identity=baseline['legacy_engine_id'] if semantic_inputs==baseline['inputs'] and toolchain==baseline['toolchain_sha256'] else digest.hexdigest()

text=f'#define THERMAL_SIM_ENGINE_ID "{identity}"\n'
(build/'generated/thermal_semantic_identity.json').write_text(json.dumps({'engine_id':identity,'legacy_exact_match':semantic_inputs==baseline['inputs'] and toolchain==baseline['toolchain_sha256'],'inputs':inputs,'compiler':version.decode(),'flags':flags},indent=2)+'\n')
if not target.exists() or target.read_text()!=text:target.write_text(text)
