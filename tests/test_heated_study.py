#!/usr/bin/env python3
"""Independent authoring, energy, A/B, recovery and real MCP qualification."""
import argparse,copy,json,math,os,shutil,subprocess,sys,tempfile,time
from pathlib import Path
from fractions import Fraction
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import heated_study as s
import heated_member as h
import electrical_heat as e
checks=0

def check(x,message):
 global checks
 if not x:raise AssertionError(message)
 checks+=1

def close(a,b,absolute=1e-10,relative=1e-9):check(abs(a-b)<=absolute+relative*max(abs(a),abs(b)),f'{a} != {b}')
def refuses(fn):
 try:fn()
 except (ValueError,OSError,KeyError,h.Refusal):check(True,'refusal');return
 raise AssertionError('expected refusal')

def main():
 p=argparse.ArgumentParser();p.add_argument('--native',required=True);p.add_argument('--structural',required=True);p.add_argument('--output',required=True);a=p.parse_args();out=Path(a.output).absolute();out.mkdir()
 def run(d,label,**kw):return s.run(d,a.native,a.structural,out/label,**kw)
 docs=[s.example(i) for i in range(3)];views=[];paths=[]
 for i,d in enumerate(docs):
  normal,prepared=s.validate(d,a.native);check(normal==d,'lossless normalization')
  e.write_new(out/f'example-{i}.json',e.encoded(d));check(s.normalize(e.decode(e.read(out/f'example-{i}.json')),out/f'example-{i}.json')==d,'roundtrip')
  path,view=run(d,f'example-{i}');paths.append(path);views.append(view)
  for row in view['samples']:
   close(row['stored_change_j'],row['source_j']+sum(row['boundary_into_j']),1e-10);close(row['residual_j'],0,1e-10)
   lengths=[g['end_m']-g['begin_m'] for g in view['geometry']];alpha=d['expansion_per_k'];E=d['material']['youngs_modulus_pa'];area=d['area_m2'];tref=d['stress_free_temperature_k']
   thermal_extension=sum(L*alpha*(T-tref) for L,T in zip(lengths,row['temperature_k']));N=-thermal_extension/(d['length_m']/(E*area))
   close(row['cases']['free']['displacement_m'][-1][0],thermal_extension,1e-12)
   close(row['cases']['restrained']['right_reaction_n'][0],N,1e-6)
   close(max(row['cases']['restrained']['compression_pa']),max(0,-N/area),1e-3)
 check(views[0]['samples'][-1]['temperature_k'][0]>max(views[1]['samples'][-1]['temperature_k'])>max(views[2]['samples'][-1]['temperature_k']),'matched cooling perturbation')
 # Existing demo, recreated through new authoring: compare actual owner fields, not new source hashes.
 legacy=h.run(ROOT/'examples/heated_member.json',a.native,a.structural,out/'legacy')
 check(legacy['samples']==views[0]['samples'],'existing demo bit-identical numerical parity')
 # Independent single-cell BE recurrence and continuous piecewise-power Robin limit.
 ledger=e.decode(e.read(docs[0]['electrical']['source_path']));ids={x['component_id'] for x in docs[0]['electrical']['allocations']}
 for ambient in (0,1):
  base=copy.deepcopy(docs[ambient]);base['cells']=1;errors=[]
  for factor in (1,2,4):
   d=copy.deepcopy(base);d['step_den']*=factor;d['steps']*=factor;d['samples']=[x*factor for x in base['samples']]
   _,v=run(d,f'oracle-{ambient}-{factor}');dt=float(Fraction(d['step_num'],d['step_den']));C=d['layer']['cv_min']*d['area_m2']*d['length_m'];T=d['layer']['initial_k'];G=sum(0 if x['kind']==0 else d['area_m2']/(d['length_m']/(2*d['layer']['k_min'])+1/x['h_w_m2_k']+x['contact_m2_k_w']) for x in d['ends']);env=d['ends'][0]['temperature_k'];history=[T]
   for step in range(d['steps']):
    lo=Fraction(step*d['step_num'],d['step_den'])*1000000;hi=Fraction((step+1)*d['step_num'],d['step_den'])*1000000
    energy=sum(float(max(Fraction(0),min(hi,x['end_us'])-max(lo,x['begin_us']))/1000000)*sum(c['dissipated_power_w'] for c in x['components'] if c['id'] in ids) for x in ledger['intervals'])
    T=(C*T+energy+dt*G*env)/(C+dt*G);history.append(T)
   for row in v['samples']:close(row['temperature_k'][0],history[row['sample']],1e-9)
   exact=base['layer']['initial_k']
   for interval in ledger['intervals']:
    dt_source=(interval['end_us']-interval['begin_us'])/1e6;P=sum(c['dissipated_power_w'] for c in interval['components'] if c['id'] in ids)
    exact=exact+P*dt_source/C if G==0 else env+P/G+(exact-env-P/G)*math.exp(-G*dt_source/C)
   errors.append(abs(v['samples'][-1]['temperature_k'][0]-exact))
  if ambient:check(errors[2]<errors[1]<errors[0],'Robin time refinement toward continuous exact solution')
 # Same pair -> exact zero; swapping -> antisymmetric signed fields.
 same=s.comparison(paths[0],paths[0]);ab=s.comparison(paths[0],paths[1]);ba=s.comparison(paths[1],paths[0])
 for x,y,z in zip(same['samples'],ab['samples'],ba['samples']):
  for key in ('source_j','stored_change_j','residual_j'):check(x[key]==0,'identical pair zero');close(y[key],-z[key],0,0)
  for tx,ty,tz in zip(x['temperature_k'],y['temperature_k'],z['temperature_k']):check(tx==0,'zero temperature difference');close(ty,-tz,0,0)
 check(any('h_w_m2_k' in x['field'] for x in ab['changes']),'actual changed input shown')
 # Independent-process recovery through generated originals.
 part,_=run(docs[0],'partial',until=9,stop_after='thermal');recovered=h.run(part,a.native,a.structural,out/'recovered',resume=part)
 check(recovered['samples']==views[0]['samples'],'split-run exact fields')
 # Unsupported physical/grid/mapping profiles, changed ledger and malformed inputs refuse.
 for key,value in [('cells',0),('samples',[0,3.5,100]),('stress_free_temperature_k',-1),('area_m2',-1)]:
  d=copy.deepcopy(docs[0]);d[key]=value;refuses(lambda:s.validate(d,a.native))
 d=copy.deepcopy(docs[0]);d['feedback']=True;refuses(lambda:s.validate(d,a.native))
 d=copy.deepcopy(docs[0]);d['electrical']['source_sha256']='0'*64;refuses(lambda:s.validate(d,a.native))
 d=copy.deepcopy(docs[0]);d['cells']=2;different,_=run(d,'different-grid');refuses(lambda:s.comparison(paths[0],different))
 d=copy.deepcopy(docs[0]);d['samples']=[0,100];different,_=run(d,'different-times');refuses(lambda:s.comparison(paths[0],different))
 # Maximum admitted cells/samples must still fit the real native response bounds.
 maximum=copy.deepcopy(docs[0]);maximum['cells']=8;maximum['samples']=list(range(0,99,7))+[100]
 maxpath,_=run(maximum,'maximum');maxcomp=s.comparison(maxpath,maxpath);check(len(e.encoded(maxcomp))<44000,'maximum comparison bound')
 # Durable copies inspect without original scenario/input paths; re-open must reproduce exact comparison.
 before={str(p):e.sha(e.read(p)) for root in paths[:2] for p in Path(root).rglob('*') if p.is_file()}
 exported=s.export_pair(paths[0],paths[1],out/'study');check(s.replay(out/'study')==exported,'frozen replay parity')
 for path,digest in before.items():check(e.sha(e.read(path))==digest,'comparison does not mutate source')
 shutil.move(out/'example-0',out/'original-hidden');check(s.replay(out/'study')==exported,'standalone frozen replay');shutil.move(out/'original-hidden',out/'example-0')
 refuses(lambda:s.export_pair(paths[0],paths[1],out/'study'))
 saved=e.read(out/'study/comparison.json');(out/'study/comparison.json').write_bytes(saved+b' ');refuses(lambda:s.replay(out/'study'));(out/'study/comparison.json').write_bytes(saved)
 (out/'study/study.json').rename(out/'study/marker-hidden');refuses(lambda:s.replay(out/'study'));(out/'study/marker-hidden').rename(out/'study/study.json')
 # Native shared dispatcher + async guards + accepted-view preservation.
 n=e.Native(a.native)
 try:
  n.call('study_example',{'index':0});n.call('study_validate');n.call('study_save',{'path':str(out/'native-scenario.json')});check(e.decode(e.read(out/'native-scenario.json'))==docs[0],'native save exact authored fields')
  bad=copy.deepcopy(docs[0]);bad['cells']=0;old=n.call('study_inspect')['study']['draft'];refuses(lambda:n.call('study_replace',{'scenario':bad}));check(n.call('study_inspect')['study']['draft']==old,'failed replace preserves draft')
  n.call('study_run',{'path':str(out/'native-run')});deadline=time.monotonic()+60
  while True:
   state=n.call('study_inspect')['study']
   if not state['busy']:break
   check(time.monotonic()<deadline,'bounded worker');time.sleep(.02)
  check('result' in state,state['message']);check(h.inspect(state['result'])['samples']==views[0]['samples'],'native worker numerical parity')
  n.call('study_keep');n.call('study_clone',{'name':'Variant cooling'});candidate=copy.deepcopy(docs[1]);candidate['name']='Variant cooling';n.call('study_replace',{'scenario':candidate});n.call('study_run',{'path':str(out/'native-candidate')})
  while n.call('study_inspect')['study']['busy']:time.sleep(.02)
  check(n.call('study_compare')['study']['comparison']['samples']==ab['samples'],'native comparison parity')
  stale=n.meta['revision']-1;n.proc.stdin.write(e.encoded(dict(op='study_example',args={'index':0},instance=n.meta['instance'],revision=stale)));n.proc.stdin.flush();check(not json.loads(n.proc.stdout.readline())['ok'],'stale revision refuses')
  n.call('study_run',{'path':str(out/'native-cancel')})
  try:n.call('study_cancel')
  except ValueError:pass # An already-completed worker is allowed to win the race.
  check('baseline' in n.call('study_inspect')['study'],'cancellation preserves baseline')
 finally:n.close()
 # Actual JSON-RPC MCP tool discovery and full workflow, not a Python Backend-only probe.
 proc=subprocess.Popen([sys.executable,'-B',str(ROOT/'tools/thermal_mcp.py'),'--native',a.native,'--root',str(ROOT.parents[1])],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
 serial=0
 def rpc(method,params,notification=False):
  nonlocal serial
  serial+=1;msg=dict(jsonrpc='2.0',method=method,params=params)
  if not notification:msg['id']=serial
  proc.stdin.write(json.dumps(msg)+'\n');proc.stdin.flush()
  if notification:return
  r=json.loads(proc.stdout.readline());check(r.get('id')==serial,'MCP RPC identity');return r
 def tool(op,args=None,ok=True):
  r=rpc('tools/call',dict(name='thermal_'+op,arguments=args or {}))['result'];check(r.get('isError',False)!=ok,'MCP success/refusal '+op);return json.loads(r['content'][0]['text']) if not r.get('isError') else r
 try:
  rpc('initialize',dict(protocolVersion='2025-03-26',clientInfo=dict(name='study-qualification',version='1'),capabilities={}));rpc('notifications/initialized',{},True)
  names={x['name'] for x in rpc('tools/list',{})['result']['tools']};check({'thermal_study_replace','thermal_study_compare','thermal_study_resume'}<=names,'typed tool inventory')
  def mutate(op,args=None,ok=True):
   rev=tool('study_inspect')['revision'];return tool(op,dict(expected_revision=rev,**(args or {})),ok)
  mutate('study_example',{'index':0});draft=tool('study_inspect')['study']['draft'];check(draft==docs[0],'MCP/native example parity')
  # Output under configured root; no filesystem mutation outside this task-owned root.
  mcp_root=Path(tempfile.mkdtemp(prefix='mcp-proof-'))
  # Caller creates the root before this test; sandbox/platform permissions remain separate.
  mutate('study_save',{'path':str(mcp_root/'scenario.json')});mutate('study_open',{'path':str(mcp_root/'scenario.json')})
  mutate('study_run',{'path':str(mcp_root/'a')})
  while tool('study_inspect')['study']['busy']:time.sleep(.03)
  state=tool('study_inspect')['study'];check('result' in state,state['message']);mutate('study_keep');mutate('study_replace',{'scenario':docs[1]});mutate('study_run',{'path':str(mcp_root/'b')})
  while tool('study_inspect')['study']['busy']:time.sleep(.03)
  got=mutate('study_compare')['study']['comparison'];check(got['samples']==ab['samples'],'actual MCP comparison parity')
  mutate('study_export',{'path':str(mcp_root/'study')});mutate('study_replay',{'path':str(mcp_root/'study')});mutate('study_open',{'path':'/private/tmp/outside-root.json'},False)
 finally:
  proc.stdin.close();proc.wait(timeout=10)
 report=dict(checks=checks,examples=[dict(name=d['name'],final_temperature_k=max(v['samples'][-1]['temperature_k']),free_tip_m=v['samples'][-1]['cases']['free']['displacement_m'][-1][0],restrained_reaction_n=v['samples'][-1]['cases']['restrained']['right_reaction_n'][0]) for d,v in zip(docs,views)],study=str(out/'study'),native=a.native,structural=a.structural)
 (out/'qualification.json').write_bytes(e.encoded(report));print(json.dumps(report))
if __name__=='__main__':main()
