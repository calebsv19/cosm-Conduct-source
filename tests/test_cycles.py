"""Independent TS9 cycle references, exact recovery, handoff and command refusal."""
import copy,json,math,subprocess,sys,tempfile
from pathlib import Path
native=str(Path(sys.argv[1]).resolve());root=Path(__file__).resolve().parents[1];checks=0
class Native:
 def __init__(self):self.p=subprocess.Popen([native],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True);self.meta={};self.call('inspect')
 def call(self,op,args={},ok=True):
  global checks
  self.p.stdin.write(json.dumps({'op':op,'args':args,**self.meta})+'\n');self.p.stdin.flush();x=json.loads(self.p.stdout.readline());assert x['ok']==ok,x;self.meta.update({k:x[k] for k in ('instance','revision')});checks+=1;return x
 def inspect(self,sample=None):return self.call('inspect',{} if sample is None else {'sample':sample})['state']
 def example(self,index):return self.call('examples',{'index':index})['scenario']
 def replace(self,s):return self.call('replace',{'scenario':s})
 def advance(self,n):
  while n:self.call('step',{'steps':min(64,n)});n-=min(64,n)
 def finish(self):self.advance(self.inspect()['scenario']['steps']-self.inspect()['completed_steps']);return self.inspect()
 def close(self):self.p.stdin.close();assert self.p.wait(timeout=3)==0
n=Native();report={};errors=[]
# Fixed continuous ODE on each interval; native BE has first-order time error.
for dt in (100,50,25):
 s=n.example(3);s.update(step_num=dt,steps=6000//dt);s['layers'][0]['cells']=1
 for i,phase in enumerate(s['power_schedule']):phase['end_step']=(i+1)*2000//dt
 n.replace(s);n.finish();c=s['layers'][0]['cv_min']*s['area_m2']*s['layers'][0]['thickness_m'];g=sum(s['area_m2']/(1/e['h_w_m2_k']+s['layers'][0]['thickness_m']/(2*s['layers'][0]['k_min'])) for e in s['ends']);t=293.15;be=293.15;error=0;source=0
 for step in range(1,s['steps']+1):
  watts=10 if step<=2000//dt else 3 if step<=4000//dt else 0;be=(c*be+dt*(g*293.15+watts))/(c+dt*g);t=293.15+watts/g+(t-293.15-watts/g)*math.exp(-g*dt/c);x=n.inspect(step);assert abs(be-x['temperature_k'][0])<1e-8;error=max(error,abs(t-x['temperature_k'][0]));source+=watts*dt;assert abs(x['source_j']-source)<1e-8
 assert n.inspect(4000//dt)['temperature_k'][0]>n.inspect()['temperature_k'][0]>293.15
 errors.append(error)
assert all(1.7<a/b<2.3 for a,b in zip(errors,errors[1:])),errors;report['continuous_time_errors_k']=errors
with tempfile.TemporaryDirectory(prefix='thermal-ts9-cycles-') as temp:
 out=Path(temp)
 for index in (3,4,5):
  s=n.example(index);n.replace(s);final=n.finish();assert abs(final['source_j']-26000)<1e-8;assert max(final['temperature_k'])>293.15
  assert max(n.inspect(400)['temperature_k'])>max(final['temperature_k']);path=out/f'example{index}.json';n.call('result_export',{'path':str(path)});n.call('result_replay',{'path':str(path)});assert n.inspect()['temperature_k']==final['temperature_k'];report[f'example{index}']={'final_k':final['temperature_k'],'closure_j':final['balance_residual_j']}
 # Separate spatial study at fixed dt/horizon; layer means compare exact sample times.
 histories=[]
 for mesh in (2,4,8,16):
  s=n.example(4)
  for layer in s['layers']:layer['cells']=mesh
  n.replace(s);n.finish();path=out/f'mesh{mesh}.json';n.call('result_export',{'path':str(path)});rows=json.loads(path.read_text())['payload']['trace']['samples'];histories.append([[sum(float.fromhex(v) for v in row[l*mesh:(l+1)*mesh])/mesh for l in range(2)] for row in rows])
 changes=[max(abs(x-y) for a,b in zip(left,right) for x,y in zip(a,b)) for left,right in zip(histories,histories[1:])];assert all(2.8<a/b<5 for a,b in zip(changes,changes[1:])),changes;report['fixed_time_mesh_changes_k']=changes
 # Mesh-independent total source and layer allocation; isolated cycle is analytic.
 for cells in (1,3,8,16):
  s=n.example(3);s['layers'][0]['cells']=cells;s['ends'][0]['kind']=s['ends'][1]['kind']=0;n.replace(s);x=n.finish();assert abs(x['source_j']-26000)<1e-8 and max(abs(t-306.15) for t in x['temperature_k'])<1e-8
 s=n.example(3);s['ends'][0]['kind']=s['ends'][1]['kind']=0;s['power_schedule'][1]['power_w']=[-5];n.replace(s);x=n.finish();assert abs(x['source_j']-20000)<1e-8 and abs(x['sink_j']-10000)<1e-8 and max(abs(t-298.15) for t in x['temperature_k'])<1e-8
 # Bounded affine Cv/k with isolated integrated heat has an independent enthalpy inversion.
 s=n.example(3);s['ends'][0]['kind']=s['ends'][1]['kind']=0;l=s['layers'][0];l.update(cv_min=8e5,cv_max=12e5,k_min=1,k_max=3);n.replace(s);x=n.finish();theta=l['initial_k']-l['min_k'];slope=(l['cv_max']-l['cv_min'])/(l['max_k']-l['min_k']);h=l['cv_min']*theta+.5*slope*theta*theta+26000/(s['area_m2']*l['thickness_m']);expected=l['min_k']+2*h/(l['cv_min']+math.sqrt(l['cv_min']**2+2*slope*h));assert max(abs(t-expected) for t in x['temperature_k'])<1e-8
 # Exact split recovery on both sides of both switches, in a fresh native process.
 s=n.example(3);n.replace(s);n.finish();full=out/'full.json';n.call('result_export',{'path':str(full)});trace=json.loads(full.read_text())['payload']['trace']
 for split in (199,200,201,399,400,401):
  n.replace(s);n.advance(split);checkpoint=out/f'checkpoint{split}';n.call('checkpoint_save',{'path':str(checkpoint)});m=Native();m.call('checkpoint_open',{'path':str(checkpoint)});assert m.inspect()['completed_steps']==split;m.finish();result=out/f'split{split}.json';m.call('result_export',{'path':str(result)});assert json.loads(result.read_text())['payload']['trace']==trace;m.close()
 # Invalid schema/schedule must retain complete accepted values and revision.
 before=n.inspect()
 invalid=[]
 for key,value in [('power_schedule',[]),('axis','world-x'),('assembly_id','')]:q=copy.deepcopy(s);q[key]=value;invalid.append(q)
 for end in (0,200,601):q=copy.deepcopy(s);q['power_schedule'][1]['end_step']=end;invalid.append(q)
 q=copy.deepcopy(s);q['power_schedule'][-1]['end_step']=599;invalid.append(q)
 q=copy.deepcopy(s);q['power_schedule'][0]['power_w']=[1,2];invalid.append(q)
 q=copy.deepcopy(s);q['layers'][0]['power_w']=1;invalid.append(q)
 for q in invalid:n.call('replace',{'scenario':q},False);assert n.inspect()==before
 # Corrupt spatial metadata/next execution step refuses even with recomputed corruption checksum.
 def checksum(payload):
  data=json.dumps(payload,separators=(',',':'),ensure_ascii=False).encode();h=14695981039346656037
  for b in data:h=((h^b)*1099511628211)&((1<<64)-1)
  return f'{h:016x}'
 for field in ('spatial','next_step'):
  j=json.loads(full.read_text());assert checksum(j['payload'])==j['checksum_fnv1a64']
  if field=='spatial':j['payload']['trace']['spatial']['cells'][0]['end_m']=123
  else:j['payload']['trace']['next_step']=599
  j['checksum_fnv1a64']=checksum(j['payload']);bad=out/f'bad-{field}.json';bad.write_text(json.dumps(j,separators=(',',':')));n.call('result_replay',{'path':str(bad)},False);assert n.inspect()==before
 # Consumer validates natively, then extracts explicit coordinate/time identity; wrong mapping refuses.
 cmd=[sys.executable,str(root/'tools/temperature_samples.py'),str(full),'--native',native,'--assembly','thermal-stack-1','--axis','along_member','--cell','layer-1:0','--samples','0,200,400,600'];sample=json.loads(subprocess.check_output(cmd,text=True));assert sample['observations'][-1]['time_num']==6000 and sample['structural_stress_free_temperature_k'] is None
 bad=cmd.copy();bad[bad.index('along_member')]='through_thickness';assert subprocess.run(bad,capture_output=True).returncode==2
 # Largest admitted cycle result, with two complete traces and spatial metadata.
 large=n.example(3);base=copy.deepcopy(large['layers'][0]);large['layers']=[];large['steps']=1000
 for i in range(4):layer=copy.deepcopy(base);layer.update(id=f'material-{i}',cells=16);large['layers'].append(layer)
 large['power_schedule']=[{'end_step':500,'power_w':[5,0,0,0]},{'end_step':1000,'power_w':[0,0,0,0]}];n.replace(large);n.finish();n.call('keep_reference');path=out/'largest-cycle.json';n.call('result_export',{'path':str(path)});assert path.stat().st_size<16*1024*1024;n.call('result_replay',{'path':str(path)});report['maximum_cycle_result_bytes']=path.stat().st_size
 # Scenarios authored by MCP must serialize into this identical native path.
 p=subprocess.Popen([sys.executable,str(root/'tools/thermal_mcp.py'),'--native',native,'--root',str(out)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
 def rpc(method,params={},ident=1):
  q={'jsonrpc':'2.0','method':method,'params':params}
  if ident is not None:q['id']=ident
  p.stdin.write(json.dumps(q)+'\n');p.stdin.flush()
  if ident is not None:return json.loads(p.stdout.readline())
 rpc('initialize',{'protocolVersion':'2025-03-26','capabilities':{},'clientInfo':{'name':'cycles','version':'1'}});rpc('notifications/initialized',{},None)
 def tool(op,args={}):
  x=rpc('tools/call',{'name':'thermal_'+op,'arguments':args})['result'];assert not x.get('isError'),x;return json.loads(x['content'][0]['text'])
 rev=tool('inspect')['revision'];rev=tool('replace',{'expected_revision':rev,'scenario':s})['revision'];rev=tool('scenario_save',{'expected_revision':rev,'path':'mcp-cycle.json'})['revision'];assert json.loads((out/'mcp-cycle.json').read_text())==s
 for _ in range(10):rev=tool('step',{'expected_revision':rev,'steps':60})['revision']
 rev=tool('result_export',{'expected_revision':rev,'path':'mcp-result.json'})['revision'];assert json.loads((out/'mcp-result.json').read_text())['payload']['trace']==trace
 p.stdin.close();assert p.wait(timeout=4)==0
report['split_run']='bit-identical full trace at199/200/201/399/400/401 across processes';report['checks']=checks;n.close();print('PASS TS9 cycles',json.dumps(report))
