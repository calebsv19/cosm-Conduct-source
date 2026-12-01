"""Fresh headless receiver qualification; selected PhysicsSim is read-only."""
import hashlib,json,os,shlex,subprocess,sys
from pathlib import Path
from inert_inputs import selected
from prepare_dependencies import THERMAL_CORE, verify_public, verify_thermal_core
ROOT=Path(__file__).resolve().parents[1]
workspace=Path(os.environ.get('CONDUCT_DEPS_DIR', ROOT/'build/dependencies')).resolve()
verify_thermal_core()
verify_public(workspace)
physics=workspace/'kinetic';shared=workspace/'shared'
out=Path(sys.argv[1]).absolute()
assert out!=ROOT and out not in ROOT.parents and not any(p.is_symlink() for p in (out,*out.parents))
assert not out.exists(), 'select a fresh task-owned receiver build root'
out.mkdir(parents=True);(out/'.thermal_receiver_build.json').write_text(json.dumps(dict(source=str(ROOT),build=str(out)))+'\n')
gas,_,headers,inputs,producer=selected(ROOT,workspace)
core=[THERMAL_CORE/f'src/{n}.c' for n in ('core_thermal','core_thermal_rod','core_thermal_material','core_thermal_material_rod')]+[shared/f'core/core_sim/src/{n}.c' for n in ('core_sim_time','core_sim_schedule','core_sim_exchange')]
host=[ROOT/'src/experiment/participant.c',ROOT/'src/coupling/inert.c',ROOT/'src/coupling/receiver.c']
fixture=ROOT/'examples/inert_receiver_fire_face.json';f=json.loads(fixture.read_text())
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
# Producer identity describes its selected sources, not the receiver or legacy UI host.
producer_inputs={str(p):sha(p) for p in sorted(set(gas+[p for p in headers if p.is_relative_to(physics)]+[physics/'VERSION']))}
producer=hashlib.sha256(json.dumps(producer_inputs,sort_keys=True).encode()).hexdigest()
inputs.update({str(p):sha(p) for p in core+host+[ROOT/'src/coupling/receiver.h',ROOT/'src/coupling/receiver_cli.c',ROOT/'tests/test_receiver.c',ROOT/'tests/receiver_weak_repro.c',fixture,Path(__file__)]})
source=hashlib.sha256(json.dumps(inputs,sort_keys=True).encode()).hexdigest();support=hashlib.sha256(json.dumps(f['comparison_gas_support'],sort_keys=True,separators=(',',':')).encode()).hexdigest()
cc=shlex.split(os.environ.get('CC','cc'));flags=['-std=c11','-O2','-Wall','-Wextra','-Werror','-ffp-contract=off']
if len(sys.argv)>2 and sys.argv[2]=='sanitize':flags+=['-O1','-fsanitize=address,undefined','-fno-omit-frame-pointer']
includes=[ROOT/'include',ROOT/'src/coupling',physics/'include',physics/'src/tools',THERMAL_CORE/'include',shared/'core/core_sim/include']
ids=dict(SOURCE=source,FIXTURE=sha(fixture),PRODUCER=producer,SUPPORT=support)
command=cc+flags+['-I'+str(p) for p in includes]+['-DTHERMAL_RECEIVER_'+k+'_ID="'+v+'"' for k,v in ids.items()]
for name,driver in [('solid_receiver_proof',ROOT/'src/coupling/receiver_cli.c'),('test_receiver',ROOT/'tests/test_receiver.c'),('receiver_weak_repro',ROOT/'tests/receiver_weak_repro.c')]:
 subprocess.run(command+[str(p) for p in gas+core+host+[driver]]+['-lm','-o',str(out/name)],check=True)
assert all(sha(Path(p))==h for p,h in inputs.items()), 'selected source changed during build; refuse qualification'
(out/'identity.json').write_text(json.dumps(dict(source=source,producer=producer,support=support,fixture=sha(fixture),compiler=subprocess.check_output(cc+['--version'],text=True),flags=flags,inputs=inputs,producer_inputs=producer_inputs),indent=2)+'\n')
print('PASS fresh contained receiver build; numerical owners unchanged')
