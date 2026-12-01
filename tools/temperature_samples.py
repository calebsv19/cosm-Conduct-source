#!/usr/bin/env python3
"""Read-only extraction of accepted TS9 cell temperatures; no structural calculation."""
import argparse,hashlib,json,subprocess
from fractions import Fraction
from pathlib import Path

def unique(pairs):
 out={}
 for k,v in pairs:
  if k in out:raise ValueError('duplicate key')
  out[k]=v
 return out

def extract(path,native,assembly,axis,cell,samples):
 path=Path(path).resolve();data=path.read_bytes()
 if len(data)>16*1024*1024:raise ValueError('result bound')
 j=json.loads(data,object_pairs_hook=unique,parse_constant=lambda x:(_ for _ in ()).throw(ValueError(x)))
 if j['schema']!='thermal-assembly-result-v2-observations-only':raise ValueError('TS9 observations-only result required')
 p=subprocess.Popen([str(Path(native).resolve())],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True);meta={}
 def call(op,args):
  p.stdin.write(json.dumps({'op':op,'args':args,**meta})+'\n');p.stdin.flush();x=json.loads(p.stdout.readline());meta.update({k:x[k] for k in ('instance','revision')});return x
 try:
  call('inspect',{});response=call('result_replay',{'path':str(path)})
  if not response['ok']:raise ValueError('native result identity/time/geometry/energy validation refused')
  if path.read_bytes()!=data:raise ValueError('file changed during validation')
  t=j['payload']['trace'];s=t['scenario'];sp=t['spatial']
  if sp['assembly_id']!=assembly or sp['axis']!=axis or axis not in ('along_member','through_thickness'):raise ValueError('explicit assembly and axis mapping required')
  if len(set(x['cell_id'] for x in sp['cells']))!=len(sp['cells']):raise ValueError('duplicate cell identity')
  index=next(i for i,x in enumerate(sp['cells']) if x['cell_id']==cell);observations=[]
  for n in samples:
   if not isinstance(n,int) or n<0 or n>=len(t['samples']):raise ValueError('sample outside accepted history')
   time=Fraction(n*s['step_num'],s['step_den']);temp=float.fromhex(t['samples'][n][index])
   if not sp['cells'][index]['min_k']<=temp<=sp['cells'][index]['max_k']:raise ValueError('temperature range')
   observations.append({'sample':n,'time_num':time.numerator,'time_den':time.denominator,'temperature_k':temp})
  return {'assembly_id':assembly,'axis':axis,'cell':sp['cells'][index],'engine':t['engine'],'scenario_digest_fnv1a64':t['scenario_digest_fnv1a64'],'result_sha256':hashlib.sha256(data).hexdigest(),'structural_stress_free_temperature_k':None,'mapping_boundary':'Consumer must choose stress-free temperature and along-member or through-thickness correspondence; no 3D mapping supplied','observations':observations}
 finally:
  p.stdin.close();p.wait(timeout=5)

if __name__=='__main__':
 a=argparse.ArgumentParser(description=__doc__);a.add_argument('result');a.add_argument('--native',required=True);a.add_argument('--assembly',required=True);a.add_argument('--axis',required=True,choices=['along_member','through_thickness']);a.add_argument('--cell',required=True);a.add_argument('--samples',required=True);x=a.parse_args()
 try:print(json.dumps(extract(x.result,x.native,x.assembly,x.axis,x.cell,[int(n) for n in x.samples.split(',')]),indent=2,allow_nan=False))
 except (ValueError,KeyError,StopIteration,OSError) as e:a.exit(2,str(e)+'\n')
