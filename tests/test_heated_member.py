"""Independent axial references, sealed recovery, mapping and native/MCP inspection."""
import argparse,copy,json,math,os,subprocess,sys,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import heated_member as h
import electrical_heat as e
p=argparse.ArgumentParser();p.add_argument('--native',required=True);p.add_argument('--structural',required=True);p.add_argument('--output',required=True);a=p.parse_args();checks=0

def check(value,why):
 global checks
 checks+=1
 assert value,why

def close(x,y,kind):
 floor={'displacement':1e-12,'force':1e-6,'stress':1e-3,'energy':1e-10}[kind]
 check(abs(x-y)<=floor+1e-9*max(abs(x),abs(y)),(kind,x,y))

def refused(fn):
 try:fn()
 except (ValueError,OSError,KeyError,TypeError,h.Refusal):pass
 else:raise AssertionError('expected refusal')
 global checks
 checks+=1

def command(*args,ok=True):
 r=subprocess.run([sys.executable,'-B',str(ROOT/'tools/heated_member.py'),*map(str,args)],capture_output=True,text=True,timeout=45)
 check(r.returncode==(0 if ok else 1),r.stdout+r.stderr)
 return json.loads(r.stdout)

with tempfile.TemporaryDirectory(prefix='heated-qualification-',dir='/private/tmp') as td:
 root=Path(td);spec=json.loads((ROOT/'examples/heated_member.json').read_text());manifest=json.loads((ROOT/'examples/heated_member_heat.json').read_text());template=(ROOT/'examples/heated_member_model.json').read_bytes()
 (root/'losses.json').write_bytes((ROOT/'tests/fixtures/electrical-ledger.json').read_bytes());manifest['source_path']='losses.json';(root/'heat.json').write_bytes(e.encoded(manifest));(root/'model.json').write_bytes(template)
 spec.update(electrical_manifest_path='heat.json',electrical_manifest_sha256=e.sha(e.read(root/'heat.json')),structural_template_path='model.json',structural_template_sha256=e.sha(template));(root/'request.json').write_bytes(e.encoded(spec));request=root/'request.json'
 opts=['--native',a.native,'--structural',a.structural]
 full=command('run',request,*opts,'--output',root/'full')['inspection'];check(full['phase']=='complete','both cases complete')
 # Independent integrated axial eigenstrain/compliance; no adapter mechanics.
 model=json.loads(template);E=model['materials'][0]['youngs_modulus_pa'];area=model['sections'][0]['area_m2'];lengths=[g['end_m']-g['begin_m'] for g in full['geometry']];compliance=sum(L/(E*area) for L in lengths);alpha=spec['expansion_per_k'];tref=spec['stress_free_temperature_k']
 max_error=0
 for row in full['samples']:
  eps=[alpha*(t-tref) for t in row['temperature_k']];free_length=sum(L*x for L,x in zip(lengths,eps));number=-free_length/compliance
  close(row['stored_change_j'],row['source_j'],'energy');close(row['residual_j'],0,'energy')
  for case,N in [('free',0),('restrained',number)]:
   m=row['cases'][case];u=0
   for i,(L,thermal) in enumerate(zip(lengths,eps)):
    u+=L*(thermal+N/(E*area));got=m['displacement_m'][i][0];max_error=max(max_error,abs(got-u));close(got,u,'displacement')
    close(m['axial_force_n'][i],N,'force');close(m['tension_pa'][i],max(N/area,0),'stress');close(m['compression_pa'][i],max(-N/area,0),'stress')
   close(m['left_reaction_n'][0],-N,'force');close(m['right_reaction_n'][0],N if case=='restrained' else 0,'force');close(m['strain_energy_j'],.5*N*N*compliance,'energy')
 # Independent-process checkpoints: switch,thermal complete,free complete,both complete.
 partial=command('run',request,*opts,'--until',9,'--stop-after','thermal','--output',root/'partial')['inspection'];check(partial['phase']=='thermal' and partial['samples'][-1]['sample']==9,'partial thermal checkpoint')
 thermal=command('resume',root/'partial',*opts,'--stop-after','thermal','--output',root/'thermal')['inspection'];check(thermal['phase']=='thermal' and thermal['samples'][-1]['sample']==100,'thermal-complete checkpoint')
 free=command('resume',root/'thermal',*opts,'--stop-after','free','--output',root/'free')['inspection'];check(free['phase']=='free','free accepted before restrained')
 resumed=command('resume',root/'free',*opts,'--output',root/'resumed')['inspection'];check(resumed['samples']==full['samples'] and resumed['geometry']==full['geometry'] and resumed['provenance']==full['provenance'],'exact native recovery fields and source join')
 again=command('resume',root/'resumed',*opts,'--output',root/'again')['inspection'];check(again['samples']==full['samples'],'complete restart keeps accepted cases')
 # Full admitted cell/sample inspection profile and its byte bounds.
 maximum=copy.deepcopy(spec);maximum_heat=copy.deepcopy(manifest);maximum_heat['scenario']['layers'][0]['cells']=8
 (root/'maximum-heat.json').write_bytes(e.encoded(maximum_heat));maximum.update(electrical_manifest_path='maximum-heat.json',electrical_manifest_sha256=e.sha(e.read(root/'maximum-heat.json')),samples=list(range(0,99,7))+[100]);(root/'maximum.json').write_bytes(e.encoded(maximum))
 maxview=command('run',root/'maximum.json',*opts,'--output',root/'maximum')['inspection']
 check(len(maxview['samples'])==16 and len(maxview['geometry'])==8 and len(e.encoded(maxview))<=60000,'maximum admitted linked profile')
 probe=e.Native(a.native)
 try:check(probe.call('heated_open',{'path':str(root/'maximum')})['heated']['loaded'],'maximum native open')
 finally:probe.close()
 # Native linked open/select has exact string identities and bounded display echoes.
 native=e.Native(a.native)
 try:
  native.call('heated_open',{'path':str(root/'full')});state=native.call('heated_inspect')['heated'];check(state['selection']['sample']==100,'native initial selected time')
  for case in ('free','restrained'):
   for row in full['samples']:
    for i,g in enumerate(full['geometry']):
     r=native.call('heated_select',dict(case=case,sample=row['sample'],cell=g['cell_id'],show_provenance=True))['heated']
     selected=r['selected'];check(selected['geometry']==g and selected['time_num']==row['time_num'] and selected['time_den']==row['time_den'],'exact linked mapping/time')
     check(abs(selected['temperature_k']-row['temperature_k'][i])<=2*math.ulp(row['temperature_k'][i]),'Kelvin display <=2ULP')
     close(selected['mechanical']['displacement_m'][0],row['cases'][case]['displacement_m'][i][0],'displacement')
  before=native.call('heated_inspect')['heated']
  for arguments in ({'sample':3},{'cell':'other:0'},{'case':'loaded'},{'show_provenance':1}):
   raw=dict(op='heated_select',args=arguments,instance=native.meta['instance'],revision=native.meta['revision']);native.proc.stdin.write(e.encoded(raw));native.proc.stdin.flush();r=json.loads(native.proc.stdout.readline());check(not r['ok'],'invalid native selection refused');check(native.call('heated_inspect')['heated']==before,'prior view preserved')
 finally:native.close()
 # Frozen completed observations survive unavailable originals; restart refuses.
 saved=e.read(request);request.unlink();check(h.inspect(root/'full')['samples']==full['samples'],'frozen-only read');command('resume',root/'partial',*opts,'--output',root/'unavailable',ok=False);check(not (root/'unavailable').exists(),'no candidate publication');request.write_bytes(saved)
 # Wrong axis,section area,span,reference,coverage/samples and unknown feedback refuse.
 for field in ('axis','area','length','reference','samples','feedback','strain'):
  badspec=copy.deepcopy(spec);badheat=copy.deepcopy(manifest);badmodel=json.loads(template)
  if field=='axis':badheat['scenario']['axis']='through_thickness'
  elif field=='area':badmodel['sections'][0]['area_m2']*=2
  elif field=='length':badmodel['nodes'][1]['xyz_m'][0]=2
  elif field=='reference':badspec['stress_free_temperature_k']=-1
  elif field=='samples':badspec['samples']=[0,3.5,100]
  elif field=='feedback':badspec['feedback']=True
  else:badspec['expansion_per_k']=1
  (root/'badheat.json').write_bytes(e.encoded(badheat));(root/'badmodel.json').write_bytes(e.encoded(badmodel));badspec.update(electrical_manifest_path='badheat.json',electrical_manifest_sha256=e.sha(e.read(root/'badheat.json')),structural_template_path='badmodel.json',structural_template_sha256=e.sha(e.read(root/'badmodel.json')));(root/'badrequest.json').write_bytes(e.encoded(badspec))
  command('run',root/'badrequest.json',*opts,'--output',root/('bad-'+field),ok=False);check(not (root/('bad-'+field)).exists(),'invalid candidate unpublished')
  check(h.inspect(root/'full')['experiment_sha256']==full['experiment_sha256'],'accepted experiment preserved')
 # Pinned source drift and adapter/native identities block restart.
 original=e.read(root/'heat.json');(root/'heat.json').write_bytes(original+b' ');command('resume',root/'partial',*opts,'--output',root/'drift',ok=False);(root/'heat.json').write_bytes(original)
 top=root/'partial/complete.json';original=e.read(top);record=e.decode(original);record['contract']='0'*64;top.write_bytes(e.encoded(record));command('resume',root/'partial',*opts,'--output',root/'contract',ok=False);top.write_bytes(original)
 # Nested mapping corruption is refused even when the outer digest is recomputed.
 corrupt=root/'full/free/mapping.json';original=e.read(corrupt);bad=e.decode(original);bad['cells'][0]['end_m']=.123;corrupt.write_bytes(e.encoded(bad));top=root/'full/complete.json';topraw=e.read(top);record=e.decode(topraw);record['files']=h.files(root/'full');top.write_bytes(e.encoded(record));refused(lambda:h.inspect(root/'full'));corrupt.write_bytes(original);top.write_bytes(topraw)
 check(h.inspect(root/'full')['experiment_sha256']==full['experiment_sha256'],'restored accepted source identity')
 marker=root/'full/complete.json';sealed=e.read(marker);marker.unlink();refused(lambda:h.inspect(root/'full'));marker.write_bytes(sealed)
 check(h.inspect(root/'full')['experiment_sha256']==full['experiment_sha256'],'missing publication marker recovery preserves original seal')
 # Real MCP protocol: creation,recovery,linked read/selection and root/refusal.
 proc=subprocess.Popen([sys.executable,'-B',str(ROOT/'tools/thermal_mcp.py'),'--native',a.native,'--structural',a.structural,'--root',str(root)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
 sequence=0
 def rpc(method,params=None,notify=False):
  global sequence
  sequence+=1;v=dict(jsonrpc='2.0',method=method,params=params or {})
  if not notify:v['id']=sequence
  proc.stdin.write(json.dumps(v)+'\n');proc.stdin.flush()
  if not notify:return json.loads(proc.stdout.readline())
 def tool(name,args=None,ok=True):
  r=rpc('tools/call',dict(name='thermal_'+name,arguments=args or {}))['result'];check(r.get('isError',False)==(not ok),'MCP error flag');return json.loads(r['content'][0]['text']) if ok else r
 try:
  rpc('initialize',dict(protocolVersion='2025-03-26',capabilities={},clientInfo=dict(name='heated-proof',version='1')));rpc('notifications/initialized',notify=True)
  catalog=rpc('tools/list')['result']['tools']
  expected={'inspect','examples','validate','replace','step','run','pause','reset','keep_reference','compare','scenario_save','scenario_open','checkpoint_save','checkpoint_open','result_export','result_replay','external_prepare','heated_inspect','heated_open','heated_select','heated_run','heated_resume','study_inspect','study_example','study_replace','study_clone','study_validate','study_save','study_open','study_ledger','study_result','study_keep','study_compare','study_export','study_replay','study_cancel','study_run','study_resume','study_import_esp','study_import_select','study_import_accept','study_import_cancel','study_import_restore','report_inspect','report_open','report_example','report_select','report_export'}
  check(len(catalog)==len(expected) and {t['name'] for t in catalog}=={'thermal_'+n for n in expected},'exact actual MCP catalog with guided import and report controls')
  revision=tool('inspect')['revision'];r=tool('heated_run',dict(expected_revision=revision,path='request.json',output='mcp-partial',until=9,stop_after='thermal'));check(r['heated']['document']['phase']=='thermal','MCP thermal checkpoint')
  r=tool('heated_resume',dict(expected_revision=r['revision'],path='mcp-partial',output='mcp-full'));check(r['heated']['document']['phase']=='complete','MCP recovered both cases')
  r=tool('heated_select',dict(expected_revision=r['revision'],case='restrained',sample=47,cell='layer-1:2',show_provenance=True));check(r['heated']['selection']['sample']==47,'MCP linked time')
  before=tool('heated_inspect');tool('heated_select',dict(expected_revision=r['revision']-1,sample=0),False);check(tool('heated_inspect')['heated']==before['heated'],'stale MCP preserves view')
  tool('heated_open',dict(expected_revision=r['revision'],path='../outside'),False)
 finally:proc.stdin.close();check(proc.wait(timeout=5)==0,'MCP owner exit')
 report=dict(status='pass',checks=checks,samples=len(full['samples']),cells=len(full['geometry']),max_axial_displacement_error_m=max_error,final_free_tip_m=full['samples'][-1]['cases']['free']['displacement_m'][-1][0],final_restrained_axial_force_n=full['samples'][-1]['cases']['restrained']['axial_force_n'][0],recovery='independent processes at thermal switch,thermal complete,free complete,both complete',mapping='owner-validated along-member geometry/area/source/time; native and actual MCP parity',stop='no feedback')
 Path(a.output).write_bytes(e.encoded(report));print(json.dumps(report,indent=2))
