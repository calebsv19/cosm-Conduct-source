"""Contained read-only linkage to the selected PhysicsSim numerical owner."""
import hashlib,json,os,shlex,subprocess,sys
from pathlib import Path
from build_root import operate
from inert_inputs import selected
from prepare_dependencies import METADATA, THERMAL_CORE, verify_public
root=Path(__file__).resolve().parents[1]
build=Path(sys.argv[1]).absolute()
workspace=Path(os.environ.get('CONDUCT_DEPS_DIR', root/'build/dependencies')).resolve()
verify_public(workspace)
physics=workspace/'kinetic';shared=workspace/'shared'
operate('prepare',str(build))
physics_sources,host,headers,inputs,provenance=selected(root,workspace)
thermal_sources=[THERMAL_CORE/f'src/{name}.c' for name in ('core_thermal','core_thermal_rod','core_thermal_material','core_thermal_material_rod')]+[shared/f'core/core_sim/src/{name}.c' for name in ('core_sim_time','core_sim_schedule','core_sim_exchange')]
host_sources=[root/'src/experiment/participant.c',root/'src/coupling/inert.c',root/'src/coupling/proof.c']
cc=shlex.split(os.environ.get('CC','cc'));flags=['-std=c11','-O2','-Wall','-Wextra','-Werror','-ffp-contract=off']
includes=[root/'include',root/'src/coupling',THERMAL_CORE/'include',shared/'core/core_sim/include',physics/'include',physics/'src/tools']
files=physics_sources+headers+thermal_sources+host_sources+[Path(__file__),root/'scripts/build_root.py',physics/'VERSION',physics/'src/tools/physics_sim_heated_face.h',physics/'tests/cfd_heated_face_test.c',physics/'tests/cfd_heated_face_support_test.c',root/'src/coupling/inert.h',root/'include/thermal_sim/participant.h']
files += [f for base in (physics/'include/app',THERMAL_CORE/'include',shared/'core/core_sim/include') for f in base.glob('*.h')]
def hashes():return {str(f):hashlib.sha256(f.read_bytes()).hexdigest() for f in sorted(set(files))}
identity={'owner':str(physics),'owner_head':METADATA['dependencies']['kinetic']['commit'],'compiler':subprocess.check_output(cc+['--version'],text=True),'flags':flags,'inputs':hashes()}
(build/'bin').mkdir(exist_ok=True);(build/'tests').mkdir(exist_ok=True);(build/'generated').mkdir(exist_ok=True)
common=cc+flags+sum([['-I',str(p)] for p in includes],[])
if len(sys.argv)>2 and sys.argv[2]=='sanitize':
 subprocess.run(common+['-O1','-fsanitize=address,undefined','-fno-omit-frame-pointer']+list(map(str,physics_sources+thermal_sources+host_sources))+['-lm','-o',str(build/'bin/inert_proof_sanitize')],check=True)
else:
 subprocess.run(common+list(map(str,physics_sources+thermal_sources+host_sources))+['-lm','-o',str(build/'bin/inert_proof')],check=True)
 for fixture,name in [('cfd_heated_face_test.c','physics_face'),('cfd_heated_face_support_test.c','physics_face_support')]:
  subprocess.run(common+[str(physics/'tests'/fixture)]+list(map(str,physics_sources))+['-lm','-o',str(build/'tests'/name)],check=True)
assert hashes()==identity['inputs'],'Selected owning source changed while building; refuse evidence'
runner=common+['-DTHERMAL_INERT_PROVENANCE="'+provenance+'"']
if len(sys.argv)>2 and sys.argv[2]=='sanitize':runner+=['-O1','-fsanitize=address,undefined','-fno-omit-frame-pointer']
subprocess.run(runner+list(map(str,physics_sources+thermal_sources+[root/'src/experiment/participant.c']+host+[root/'src/coupling/runner_cli.c']))+['-lm','-o',str(build/'bin/inert_workbench')],check=True)
assert all(hashlib.sha256(Path(p).read_bytes()).hexdigest()==h for p,h in inputs.items()),'Coupled inputs changed during build'
(build/'generated/coupled_identity.json').write_text(json.dumps({'provenance':provenance,'inputs':inputs},indent=2)+'\n')
target=build/'generated/inert_source_identity.json'
if target.exists():assert json.loads(target.read_text())==identity,'Different owner/compiler inputs require a fresh build'
else:target.write_text(json.dumps(identity,indent=2)+'\n')
print('PASS contained inert build; selected PhysicsSim inputs unchanged')
