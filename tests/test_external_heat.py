"""Physical, conservative-transfer, durability and refusal qualification of offline heat import."""
import copy
from fractions import Fraction
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import electrical_heat as e
binary=sys.argv[1]
root=Path(__file__).resolve().parents[1]
checks=0

def check(condition):
 global checks
 assert condition
 checks+=1

def refused(fn):
 try:fn()
 except (ValueError,KeyError,TypeError,OSError):pass
 else:raise AssertionError('expected refusal')
 global checks
 checks+=1

with tempfile.TemporaryDirectory(prefix='thermal-external-test-',dir='/private/tmp') as temp:
 p=Path(temp);source=p/'source.json';source.write_bytes((root/'tests/fixtures/electrical-ledger.json').read_bytes())
 constant=(root/'tests/fixtures/electrical-constant-ledger.json').read_bytes()
 check(e.ledger((root/'tests/fixtures/electrical-wrapped-ledger.json').read_bytes())['schema']=='codework_dc_resistor_ledger_v1')
 value=e.ledger(source.read_bytes());scenario=json.loads((root/'examples/external_heat.json').read_text())['scenario']
 manifest=dict(schema='thermal-electrical-import-v1',source_path=str(source),source_sha256=e.sha(source.read_bytes()),expected_plan_id=value['plan_id'],allocations=[dict(component_id='branch.branch_1.resistor',layer_id='layer-1'),dict(component_id='source_shunt.total',layer_id='layer-1')],scenario=scenario)
 prepared=e.prepare(manifest,source.read_bytes(),source);receipt=prepared['receipt']
 expected=math.fsum(c['dissipated_energy_j'] for r in value['intervals'] for c in r['components'] if c['id'] in {'branch.branch_1.resistor','source_shunt.total'})
 check(abs(receipt['allocated_energy_j']-expected)<1e-14)
 check(receipt['unallocated_dissipation_j']>0)
 # Exact interval intersections checked independently with Fraction of binary64 J.
 for step,row in enumerate(receipt['per_step_component_j']):
  for allocation,got in zip(manifest['allocations'],row):
   want=Fraction(0)
   for interval in value['intervals']:
    overlap=max(0,min((step+1)*100000,interval['end_us'])-max(step*100000,interval['begin_us']))
    component=next(c for c in interval['components'] if c['id']==allocation['component_id'])
    want+=Fraction.from_float(component['dissipated_energy_j'])*Fraction(overlap,interval['end_us']-interval['begin_us'])
   check(abs(float(want)-got)<1e-16)
 path=p/'manifest.json';path.write_bytes(e.encoded(manifest))
 full=e.execute(path,binary,p/'full');state=full['state']
 # Insulated E=C*dT, measured per-step deposited energy and zero implicit sink.
 capacity=scenario['area_m2']*scenario['layers'][0]['thickness_m']*scenario['layers'][0]['cv_min']
 check(max(abs(t-(293.15+expected/capacity)) for t in state['temperature_k'])<1e-8)
 check(abs(state['stored_change_j']-expected)<1e-10 and abs(state['source_j']-expected)<1e-10 and state['sink_j']==0)
 for split in (1,2,9,10,47,72,73):
  e.execute(path,binary,p/f'split-{split}',split)
  resumed=e.execute(None,binary,p/f'resumed-{split}',resume=p/f'split-{split}')
  check(all(resumed['state'][key]==state[key] for key in ('energy_j','temperature_k','face_transfer_j','source_j','sink_j')))
 n=e.Native(binary)
 try:e.bundle(p/'full',n)
 finally:n.close()
 # No successful import mutates the producer.
 check(source.read_bytes()==(root/'tests/fixtures/electrical-ledger.json').read_bytes())
 # Mesh subdivision retains integral power/capacity and temperature in insulation.
 for cells in (1,4,16):
  m=copy.deepcopy(manifest);m['scenario']['layers'][0]['cells']=cells;f=p/f'mesh-{cells}.json';f.write_bytes(e.encoded(m))
  r=e.execute(f,binary,p/f'mesh-run-{cells}')['state']
  check(max(abs(t-state['temperature_k'][0]) for t in r['temperature_k'])<1e-8)
 # Multiple component losses mapped to separate thermal layers; transfers still count once.
 m=copy.deepcopy(manifest);other=copy.deepcopy(m['scenario']['layers'][0]);other.update(id='shunt-layer',cells=1);m['scenario']['layers'].append(other)
 
 for layer in m['scenario']['layers']:layer.update(cv_min=1e6,cv_max=1e6)
 m['scenario']['power_schedule'][0]['power_w']=[0,0];m['allocations'][1]['layer_id']='shunt-layer'
 f=p/'two-layer.json';f.write_bytes(e.encoded(m));two=e.execute(f,binary,p/'two-layer')['state'];check(abs(two['source_j']-expected)<1e-10)
 # Constant input, single cell, film boundaries: independent scalar discrete BE
 # and continuous exponential, with successive dt-halving over the same horizon.
 source.write_bytes(constant);cv=e.ledger(constant);errors=[];discrete=[]
 for den in (10,20,40):
  m=copy.deepcopy(manifest);m.update(source_sha256=e.sha(constant),expected_plan_id=cv['plan_id']);s=m['scenario'];s.update(step_den=den,steps=10*den);s['layers'][0]['cells']=1
  s['power_schedule']=[dict(end_step=s['steps'],power_w=[0])]
  s['ends']=[dict(kind=2,temperature_k=293.15,h_w_m2_k=h,contact_m2_k_w=0) for h in (5,10)]
  f=p/f'ambient-{den}.json';f.write_bytes(e.encoded(m));r=e.execute(f,binary,p/f'ambient-{den}')
  power=r['receipt']['allocated_energy_j']/10
  area=s['area_m2'];width=s['layers'][0]['thickness_m'];conductivity=s['layers'][0]['k_min']
  conductance=sum(area/(width/(2*conductivity)+1/h) for h in (5,10))
  equilibrium=293.15+power/conductance;dt=1/den;maximum=0;maximum_discrete=0
  n=e.Native(binary)
  try:
   n.call('replace',{'scenario':r['state']['scenario']})
   for step in range(s['steps']):
    n.call('step',{'steps':1});t=n.call('inspect')['state']['temperature_k'][0]
    exact=equilibrium+(293.15-equilibrium)*math.exp(-conductance*dt*(step+1)/capacity)
    be=equilibrium+(293.15-equilibrium)*(1+dt*conductance/capacity)**(-(step+1))
    maximum=max(maximum,abs(t-exact));maximum_discrete=max(maximum_discrete,abs(t-be))
  finally:n.close()
  errors.append(maximum);discrete.append(maximum_discrete);check(maximum_discrete<1e-8)
 ratios=[a/b for a,b in zip(errors,errors[1:])];check(all(1.7<r<2.3 for r in ratios))
 # Source drift blocks restart while frozen complete observations remain readable.
 refused(lambda:e.execute(None,binary,p/'drift-resume',resume=p/'split-9'))
 n=e.Native(binary)
 try:e.bundle(p/'full',n)
 finally:n.close()
 check(not (p/'drift-resume').exists())
 source.write_bytes((root/'tests/fixtures/electrical-ledger.json').read_bytes())
 # Adversarial source contracts: recompute file hash so validation reaches the
 # malformed physical/provenance data rather than only detecting raw drift.
 changes=[lambda v:v['intervals'][0].update(valid=False),lambda v:v['intervals'][1].update(begin_us=1),lambda v:v['intervals'][0].update(interval_id='0'*64),lambda v:v['intervals'][0]['components'][0].update(dissipated_energy_j=1),lambda v:v['intervals'][0]['components'][-1].update(dissipated_energy_j=-1),lambda v:v['totals'].update(complete=False),lambda v:v['totals'].update(known_dissipated_energy_j=1),lambda v:v['plan'].update(circuit_sha256='0'*64),lambda v:v.update(physical_hardware=True),lambda v:v.update(tolerance=dict(absolute=1,relative=1)),lambda v:v['intervals'][0]['components'].append(copy.deepcopy(v['intervals'][0]['components'][0]))]
 for mutate in changes:
  bad=copy.deepcopy(value);mutate(bad);raw=e.encoded(bad);m=copy.deepcopy(manifest);m['source_sha256']=e.sha(raw);refused(lambda:e.prepare(m,raw,source))
 for mutate in (lambda m:m['allocations'].append(m['allocations'][0]),lambda m:m['allocations'][0].update(component_id='rail.source.ideal_source'),lambda m:m['allocations'][0].update(component_id='rail.source.source_resistance'),lambda m:m['allocations'][0].update(layer_id='unknown'),lambda m:m['scenario']['layers'][0].update(power_w=1),lambda m:m['scenario']['power_schedule'][0].update(power_w=[1]),lambda m:m['scenario'].update(steps=99),lambda m:m.update(expected_plan_id='0'*64)):
  m=copy.deepcopy(manifest);mutate(m);refused(lambda:e.prepare(m,source.read_bytes(),source))
 # Unsupported schedule expansion refuses instead of smoothing the source.
 m=copy.deepcopy(manifest);m['scenario'].update(step_den=17,steps=170)
 try:
  expanded=e.prepare(m,source.read_bytes(),source)
  check(len(expanded['scenario']['power_schedule'])<=8)
 except ValueError as exc:
  check('eight-phase' in str(exc))
 refused(lambda:e.decode(b'{"a":1,"a":2}'));refused(lambda:e.decode(b'{"a":1e999}'))
 refused(lambda:e.execute(path,binary,p/'full'))
 # Changed adapter contract and corrupt checkpoint refuse without output publication.
 completion=p/'split-9/complete.json';old=completion.read_bytes();v=e.decode(old);v['contract']='0'*64;completion.write_bytes(e.encoded(v))
 refused(lambda:e.execute(None,binary,p/'changed-contract',resume=p/'split-9'));completion.write_bytes(old)
 cp=p/'split-9/checkpoint/assembly.json';old=cp.read_bytes();cp.write_bytes(old+b' ')
 refused(lambda:e.execute(None,binary,p/'corrupt',resume=p/'split-9'));cp.write_bytes(old)
 report=dict(checks=checks,allocated_j=expected,unallocated_j=receipt['unallocated_dissipation_j'],max_insulated_temperature_error_k=max(abs(t-(293.15+expected/capacity)) for t in state['temperature_k']),ambient_continuous_errors_k=errors,ambient_discrete_errors_k=discrete,refinement_ratios=ratios,split_steps=[1,2,9,10,47,72,73],source_immutable=True)
 print(json.dumps(report,indent=2))
