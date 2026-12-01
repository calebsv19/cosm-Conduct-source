"""TS8 independent physical oracles, mesh/time gates, native commands and persistence."""
import copy,json,math,os,subprocess,sys,tempfile
from pathlib import Path
binary=sys.argv[1];checks=0
class Native:
 def __init__(self):
  self.process=subprocess.Popen([binary],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
  self.meta=self.call('inspect');self.initial=self.meta['state']
 def call(self,op,args=None,success=True,revision=None):
  global checks
  request={'op':op,'args':args or {}}
  if hasattr(self,'meta'):request.update(instance=self.meta['instance'],revision=self.meta['revision'] if revision is None else revision)
  self.process.stdin.write(json.dumps(request,allow_nan=False)+'\n');self.process.stdin.flush();line=self.process.stdout.readline();assert line,(op,self.process.poll());r=json.loads(line);assert r['ok']==success,(op,r);self.meta=r;checks+=1;return r
 def example(self,n):return self.call('examples',{'index':n})['scenario']
 def replace(self,scenario):self.call('replace',{'scenario':scenario})
 def inspect(self):return self.call('inspect')['state']
 def finish(self):
  state=self.inspect()
  while state['completed_steps']<state['scenario']['steps']:
   self.call('step',{'steps':min(64,state['scenario']['steps']-state['completed_steps'])});state=self.inspect()
  scale=max(1,abs(state['stored_change_j'])+abs(state['source_j'])+abs(state['sink_j'])+sum(abs(x) for x in state['face_transfer_j']))
  assert abs(state['balance_residual_j'])<=8192*sys.float_info.epsilon*scale*(state['completed_steps']+1)
  return state
 def close(self):self.process.stdin.close();assert self.process.wait(timeout=3)==0
n=Native();report={}
# Geometry/capacity/source invariant under layer subdivision; independent E=C*dT.
mesh=[]
for cells in (1,3,4,8,16):
 s=n.example(1);s['layers'][0]['cells']=cells;n.replace(s);r=n.finish()
 expected=300+5*6000/(.1*.01*1e6)
 assert max(abs(t-expected) for t in r['temperature_k'])<1e-8
 assert abs(r['source_j']-30000)<1e-7 and abs(r['stored_change_j']-30000)<1e-7
 mesh.append({'cells':cells,'temperature_k':r['temperature_k'][0],'residual_j':r['balance_residual_j']})
report['mesh_invariant_heater']=mesh
# Constant-property steady series resistance includes both films and one contact once.
s=n.example(0);s.update(area_m2=.5,step_num=1,step_den=10,steps=200)
for i,l in enumerate(s['layers']):l.update(cells=4,cv_min=100,cv_max=100,k_min=.4 if i==0 else 2,k_max=.4 if i==0 else 2,initial_k=300,contact_left=0 if i==0 else .05)
s['ends']=[{'kind':2,'temperature_k':320,'h_w_m2_k':5,'contact_m2_k_w':0},{'kind':2,'temperature_k':280,'h_w_m2_k':10,'contact_m2_k_w':0}]
# Original fast thin-wall grids must complete without changing physics.
refusals=[]
for denominator in (10,100):
 coarse=copy.deepcopy(s);coarse.update(step_num=1,step_den=denominator)
 n.replace(coarse);r=n.finish();assert r['completed_steps']==200;refusals.append(coarse)
# Independently authored equilibrium tests the film/contact series law directly.
s.update(step_num=1,step_den=1,steps=20)
for l in s['layers']:l.update(cells=1,cv_min=1e6,cv_max=1e6)
q=40/(1/(5*.5)+.02/(.4*.5)+.05/.5+.01/(2*.5)+1/(10*.5));expected=[];resistance=1/(5*.5)
for i,l in enumerate(s['layers']):
 if i:resistance+=l['contact_left']/.5
 width=l['thickness_m']/l['cells'];k=l['k_min']
 for cell in range(l['cells']):expected.append(320-q*(resistance+(cell+.5)*width/(k*.5)))
 l['initial_k']=expected[-1];resistance+=l['thickness_m']/(k*.5)
n.replace(s);r=n.finish();steady=max(abs(a-b) for a,b in zip(r['temperature_k'],expected));assert steady<1e-7,steady
previous=n.call('inspect',{'sample':19})['state'];power=r['face_transfer_j'][0]-previous['face_transfer_j'][0];assert abs(power-q)<1e-7,(power,q)
report['requalified_fast_wall_grids']=refusals
report['steady_series']={'flow_w':q,'max_temperature_error_k':steady,'flow_error_w':abs(power-q)}
# Independent single-cell continuous ambient model; dt changes hold horizon/physics fixed.
errors=[]
for dt in (100,50,25):
 s=n.example(2);s.update(step_num=dt,step_den=1,steps=1000//dt);s['layers'][0].update(cells=1,initial_k=310)
 n.replace(s);r=n.finish();g=.1/(.01/(2*2)+1/5)+.1/(.01/(2*2)+1/10);equilibrium=293.15+5/g;exact=equilibrium+(310-equilibrium)*math.exp(-g*1000/2000);errors.append(abs(r['temperature_k'][0]-exact))
assert all(1.8<a/b<2.2 for a,b in zip(errors,errors[1:])),errors
report['ambient_time_errors_k']=errors
# Homogeneous rod Fourier transient, four identical authored layers for mesh32.
spatial=[]
for cells in (8,16,32):
 s=n.example(0);s.update(step_num=1,step_den=1000,steps=1000,area_m2=1);template=copy.deepcopy(s['layers'][0]);s['layers']=[]
 for i in range(4):
  l=copy.deepcopy(template);l.update(id=f'L{i}',thickness_m=.25,cells=cells//4,cv_min=100,cv_max=100,k_min=1,k_max=1,initial_k=350,contact_left=0);s['layers'].append(l)
 s['ends']=[{'kind':1,'temperature_k':400,'h_w_m2_k':0,'contact_m2_k_w':0},{'kind':1,'temperature_k':300,'h_w_m2_k':0,'contact_m2_k_w':0}]
 n.replace(s);r=n.finish();exact=[]
 for i in range(cells):
  x=(i+.5)/cells;exact.append(400-100*x-sum(200/(k*math.pi)*math.sin(k*math.pi*x)*math.exp(-.01*k*k*math.pi**2) for k in range(2,200,2)))
 spatial.append(max(abs(a-b) for a,b in zip(r['temperature_k'],exact)))
assert all(2.8<a/b<5 for a,b in zip(spatial,spatial[1:])),spatial
report['spatial_fourier_errors_k']=spatial
# Nonlinear material laws survive scenario and checkpoint round-trip unchanged.
s=n.example(1);s['layers'][0].update(cv_min=8e5,cv_max=12e5,k_min=1,k_max=3)
n.replace(s);n.call('step',{'steps':7});snapshot=n.inspect()
with tempfile.TemporaryDirectory(prefix='thermal-ts8-store-') as temp:
 root=Path(temp);scenario=root/'scenario.json';checkpoint=root/'checkpoint';result=root/'result.json'
 n.call('scenario_save',{'path':str(scenario)});assert json.loads(scenario.read_text())==s
 n.call('scenario_save',{'path':str(scenario)},False);assert n.inspect()['completed_steps']==7
 n.call('checkpoint_save',{'path':str(checkpoint)});uninterrupted=n.finish();n.call('keep_reference');n.call('result_export',{'path':str(result)})
 n.call('checkpoint_open',{'path':str(checkpoint)});recovered=n.inspect();assert recovered['completed_steps']==7 and recovered['energy_j']==snapshot['energy_j']
 split=n.finish();assert split['energy_j']==uninterrupted['energy_j'] and split['face_transfer_j']==uninterrupted['face_transfer_j'] and split['balance_residual_j']==uninterrupted['balance_residual_j']
 # Restore in another native process, not only in-memory reset.
 other=Native();other.call('checkpoint_open',{'path':str(checkpoint)});fresh=other.finish();assert fresh['energy_j']==uninterrupted['energy_j'];other.close()
 n.call('result_replay',{'path':str(result)});replay=n.inspect();assert replay['replay'] and replay['energy_j']==uninterrupted['energy_j'];n.call('step',{'steps':1},False);n.call('run',success=False)
 original=result.read_bytes()
 for payload in (original[:-10],original+b'extra',original.replace(b'observations-only',b'checkpoint-data'),original.replace(b'checksum_fnv1a64',b'unknown_checksum')):
  result.write_bytes(payload);n.call('result_replay',{'path':str(result)},False);assert n.inspect()['energy_j']==replay['energy_j']
 result.write_bytes(original);link=root/'link';link.symlink_to(result);n.call('result_replay',{'path':str(link)},False)
 n.call('scenario_open',{'path':str(scenario)});assert n.inspect()['completed_steps']==0
# Comparison supports different meshes and exact compatible time grids.
s=n.example(1);s.update(steps=100);n.replace(s);n.finish();n.call('keep_reference');s['layers'][0]['cells']=8;n.replace(s);n.finish();comparison=n.call('compare')['comparison'];assert max(comparison['layer_max_delta_k'])<1e-8
# Invalid/stale and a batch that exceeds the material range retain accepted state.
state=n.inspect();n.call('reset',revision=state['revision']-1,success=False);assert n.inspect()['energy_j']==state['energy_j']
for modify in (lambda x:x.update(unknown_feature=1),lambda x:x.update(area_m2=0),lambda x:x['layers'][0].update(cells=17),lambda x:x['layers'][0].update(cv_min=-1),lambda x:x['ends'][0].update(kind=2,h_w_m2_k=0)):
 bad=copy.deepcopy(s);modify(bad);n.call('replace',{'scenario':bad},False);assert n.inspect()['energy_j']==state['energy_j']
s=n.example(1);s['layers'][0].update(initial_k=440,power_w=1000);n.replace(s);before=n.inspect();n.call('step',{'steps':2},False);after=n.inspect();assert before['energy_j']==after['energy_j'] and before['completed_steps']==after['completed_steps']==0
# Full admitted mesh/history with a retained baseline must export and replay.
s=n.example(1);base=copy.deepcopy(s['layers'][0]);s['layers']=[];s['steps']=1000
for i in range(4):
 l=copy.deepcopy(base);l.update(id=f'M{i}',cells=16);s['layers'].append(l)
n.replace(s);n.finish();n.call('keep_reference')
with tempfile.TemporaryDirectory(prefix='thermal-ts8-max-') as temp:
 path=Path(temp)/'maximum-result.json';n.call('result_export',{'path':str(path)});size=path.stat().st_size;n.call('result_replay',{'path':str(path)});assert n.inspect()['completed_steps']==1000
report['maximum_result_bytes']=size
report['checks']=checks;report['split_run']='bit-identical energies, faces and budget; separate-process restore'
n.close()
if os.getenv('THERMAL_TS8_REPORT'):Path(os.environ['THERMAL_TS8_REPORT']).write_text(json.dumps(report,indent=2)+'\n')
print('PASS TS8 numerical/command/persistence',json.dumps(report))
