"""Lossless scenario/geometry persistence; unchanged numerical histories and strict refusal."""
import argparse,copy,json,subprocess,tempfile,math
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--native',type=Path,required=True);p.add_argument('--baseline',type=Path);p.add_argument('--output',type=Path,required=True);a=p.parse_args();checks=0;cases=[]
def check(v,msg):
 global checks
 checks+=1;assert v,msg
class Owner:
 def __init__(self,binary):
  self.p=subprocess.Popen([str(binary)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True);self.meta={};self.call('inspect')
 def call(self,op,args=None,ok=True):
  self.p.stdin.write(json.dumps(dict(op=op,args=args or {},**self.meta))+'\n');self.p.stdin.flush();x=json.loads(self.p.stdout.readline());check(x['ok']==ok,(op,x));self.meta={k:x[k] for k in ['instance','revision']};return x
 def finish(self,count=60):
  while count:self.call('step',dict(steps=min(count,64)));count-=min(count,64)
 def close(self):self.p.stdin.close();check(self.p.wait(timeout=5)==0,'owner exit')
a.output.parent.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='roundtrip-',dir=a.output.parent) as td:
 root=Path(td);n=Owner(a.native);old=Owner(a.baseline) if a.baseline else None;template=n.call('examples',dict(index=5))['scenario'];template.update(area_m2=1e-4,steps=60,step_num=10,step_den=3)
 for phase,end in zip(template['power_schedule'],[20,40,60]):phase['end_step']=end
 specs=[]
 for name,lengths,counts in [('repeating',[16/42,16/42,10/42],[16,16,10]),('exact',[.25,.25,.5],[16,16,10]),('irrational',[math.sqrt(2)/10,math.pi/10,.7],[3,7,11]),('single',[math.sqrt(.2)],[7])]:
  s=copy.deepcopy(template);s['layers']=[dict(s['layers'][0],id='layer-'+str(i+1),cells=c,thickness_m=L) for i,(L,c) in enumerate(zip(lengths,counts))]
  for phase in s['power_schedule']:phase['power_w']*=len(lengths)
  specs.append((name,s))
 for name,s in specs:
  n.call('replace',dict(scenario=s));n.finish();
  if old:old.call('replace',dict(scenario=s));old.finish()
  path=root/(name+'.json');oldpath=root/(name+'-old.json');n.call('result_export',dict(path=str(path)))
  if old:old.call('result_export',dict(path=str(oldpath)))
  j=json.loads(path.read_text());trace=j['payload']['trace']
  if old:check(trace['samples']==json.loads(oldpath.read_text())['payload']['trace']['samples'],'all T/E/face/source/sink samples are bit-identical to pre-fix thermal engine')
  check(trace['scenario']==s,'scenario doubles survive file bytes exactly');n.call('result_replay',dict(path=str(path)));second=root/(name+'-second.json');n.call('result_export',dict(path=str(second)));check(second.read_bytes()==path.read_bytes(),'exact repeated file export after replay')
  new=Owner(a.native);new.call('result_replay',dict(path=str(path)));new.close();cases.append(name)
  # Scenario save/open must preserve the same coefficients before any new run.
  n.call('replace',dict(scenario=s));scenario=root/(name+'-scenario.json');n.call('scenario_save',dict(path=str(scenario)));check(json.loads(scenario.read_text())==s,'scenario save bit-exact numeric fields');n.call('scenario_open',dict(path=str(scenario)));n.finish();n.call('result_export',dict(path=str(root/(name+'-reopened.json'))));check(json.loads((root/(name+'-reopened.json')).read_text())['payload']['trace']==trace,'scenario open preserves full trace')
 # Split continuation on both sides of both power boundaries and across processes.
 s=specs[0][1];n.call('replace',dict(scenario=s));n.finish();full=root/'full.json';n.call('result_export',dict(path=str(full)));trace=json.loads(full.read_text())['payload']['trace']
 for split in [19,20,21,39,40,41]:
  n.call('replace',dict(scenario=s));n.finish(split);path=root/('checkpoint-'+str(split));n.call('checkpoint_save',dict(path=str(path)));m=Owner(a.native);m.call('checkpoint_open',dict(path=str(path)));m.finish(60-split);result=root/('split-'+str(split)+'.json');m.call('result_export',dict(path=str(result)));check(json.loads(result.read_text())['payload']['trace']==trace,'bit-identical checkpoint continuation');m.close()
 # Paired reference export/replay and invalid mutation preserve accepted native state.
 n.call('replace',dict(scenario=s));n.finish();n.call('keep_reference');n.call('replace',dict(scenario=s));n.finish();pair=root/'pair.json';n.call('result_export',dict(path=str(pair)));n.call('result_replay',dict(path=str(pair)));check(n.call('compare')['comparison'] is not None,'paired reference retained');before=n.call('inspect')['state']
 bad=json.loads(pair.read_text());bad['payload']['trace']['spatial']['cells'][0]['end_m']=123;badpath=root/'corrupt.json';badpath.write_text(json.dumps(bad));n.call('result_replay',dict(path=str(badpath)),False);check(n.call('inspect')['state']==before,'corrupt replay retains accepted native state')
 # Previously valid old observations remain readable. Lossy historical failure remains explicit.
 if old:
  oldvalid=root/'exact-old.json';n.call('result_replay',dict(path=str(oldvalid)));n.call('result_replay',dict(path=str(root/'repeating-old.json')),False)
 n.close()
 if old:old.close()
report=dict(status='pass',cases=cases,checks=checks,numerical_samples='bit-identical before/after' if a.baseline else 'current-engine replay and split-run only',checkpoint_splits=[19,20,21,39,40,41],format='existing schemas/digest/checksum rules; lossless numeric JSON writing',legacy='previously valid old observations accepted; irreversibly rounded historical failure remains refused' if a.baseline else 'not part of this invocation; source compatibility qualified separately')
a.output.write_text(json.dumps(report,indent=2)+'\n');print('PASS precision roundtrip',checks,'checks')
