#!/usr/bin/env python3
"""Independent receiver/control references; weak-reference forcing and unchanged numerical gates."""
import argparse,json,math,subprocess,sys
from pathlib import Path
checks=0

def check(value,reason):
 global checks
 if not value:raise AssertionError(reason)
 checks+=1

def run(command,ok=True):
 p=subprocess.run(list(map(str,command)),capture_output=True,text=True,timeout=90)
 check((p.returncode==0)==ok,(p.returncode,p.stderr[-1000:]))
 if not ok:check(not p.stdout,'no complete accepted output on refusal');return
 return json.loads(p.stdout)

def reference_at(ticks,scenario):
 # Independent three-body continuum control. PhysicsSim still owns the actual
 # nonlocal pair law; this small uniform response is not an arrival reference.
 y=[.001,0.,0.] if scenario==3 else [20.,10.,10.] if scenario==0 else [0.,10.,10.] if scenario==1 else [20.,10.,20.]
 Gg=0. if scenario==2 else .625;Gs=2.;Cg=2.35546875;Cs=50.
 def derivative(v):
  q=Gg*(v[0]-v[1]);s=Gs*(v[1]-v[2]);return [-q/Cg,(q-s)/Cs,s/Cs]
 result={0:list(y)};dt=1/80000
 for step in range(1,max(ticks)*100+1):
  a=derivative(y);b=derivative([v+dt*x/2 for v,x in zip(y,a)]);c=derivative([v+dt*x/2 for v,x in zip(y,b)]);d=derivative([v+dt*x for v,x in zip(y,c)])
  y=[v+dt*(x+2*z+2*w+u)/6 for v,x,z,w,u in zip(y,a,b,c,d)]
  if step%100==0 and step//100 in ticks:result[step//100]=list(y)
 return result

def main():
 p=argparse.ArgumentParser();p.add_argument('--build',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();a.output.mkdir();binary=a.build/'solid_receiver_proof'
 native=run([a.build/'test_receiver']);check(native['live_bytes']==0,'no native allocations retained');weak=run([a.build/'receiver_weak_repro']);check(weak['core_status']==0 and weak['accepted_microsteps']==3 and weak['input_unchanged'],'original direct-core weak300K reproducer now accepted')
 solid=[]
 for cells in (1,2):
  errors=[]
  for rate in (400,800,1600):
   window=rate//40;dt=1/rate;steps=rate*16//5;d=run([binary,cells,.01 if cells==1 else .005,160000,.16,310,300,rate,steps,window,.025]);check(d['native_source_j']==0,'interface Q is separate from native authored source')
   C=100 if cells==1 else 50;discrete_error=continuous_error=0
   for row in d['history']:
    tick=row['tick'];t=tick/rate;Q=t
    check(abs(row['received_q_j']-Q)<1e-10,'equal received Q accounting');check(abs(row['solid_change_j']-Q)<1e-9,'native stored/received conservation');check(abs(row['balance_residual_j'])<1e-9,'independent native balance')
    if cells==1:expected=continuous=[10+Q/C]
    else:
     delta=(1-(1+4*dt/C)**(-tick))/4;exact=(1-math.exp(-4*t/C))/4
     expected=[10+Q/(2*C)+delta/2,10+Q/(2*C)-delta/2];continuous=[10+Q/(2*C)+exact/2,10+Q/(2*C)-exact/2]
    for i in range(cells):
     discrete_error=max(discrete_error,abs(row['temperature_rise_k'][i]-expected[i]));continuous_error=max(continuous_error,abs(row['temperature_rise_k'][i]-continuous[i]));check(abs(row['enthalpy_j'][i]-C*row['temperature_rise_k'][i])<1e-10,'enthalpy observation is extensive and reference identified')
   check(discrete_error<2e-10,'independent backward-Euler solid oracle');errors.append(continuous_error);solid.append(dict(cells=cells,rate=rate,discrete_error_k=discrete_error,continuous_error_k=continuous_error))
  if cells==2:check(errors[2]<errors[1]<errors[0],'solid timestep refinement')
 for q in (-.025,0):
  d=run([binary,2,.005,160000,.16,310,300,800,80,20,q]);check(abs(d['history'][-1]['received_q_j']-4*q)<1e-12,'negative/zero prescribed transfer')
 # Original physics/reference/timestep, full horizon; independent energy-mode oracle.
 weak_errors=[]
 for q in (.025,2.5e-8):
  d=run([binary,2,.005,160000,.16,300,300,800,2560,20,q]);worst=0.
  for row in d['history']:
   n=row['tick'];total=n*q/20;difference=(q*40)/.08*(-math.expm1(-n*math.log1p(.08/800)))
   expected=[(total+difference)/2,(total-difference)/2]
   for i in range(2):
    worst=max(worst,abs(row['enthalpy_j'][i]-expected[i]));check(abs(row['enthalpy_j'][i]-expected[i])<1e-10,'weak300K independent BE energy oracle')
   check(abs(row['solid_change_j']-total)<1e-10,'weak300K conserved input Q')
  weak_errors.append(dict(q_per_window_j=q,steps=2560,max_energy_error_j=worst))
 for args in [(3,.005,160000,.16,310,300,800,80,20,.025),(2,0,160000,.16,310,300,800,80,20,.025),(2,.005,160000,.16,310,300,800,79,20,.025),(2,.005,160000,.16,310,300,800,80,101,.025),(2,.005,160000,.16,310,300,800,80,20,float('nan'))]:run([binary,*args],ok=False)
 controls=[];gate=.10
 for case in native['cases']:
  rows=case['rows'];ticks={r[0] for r in rows};reference=reference_at(ticks,case['scenario']);initial=[.001,0,0] if case['scenario']==3 else [20,10,10] if case['scenario']==0 else [0,10,10] if case['scenario']==1 else [20,10,20]
  metrics=[]
  for field in range(3):
   num=sum(abs(row[1+field]-reference[row[0]][field]) for row in rows);den=sum(abs(reference[row[0]][field]-initial[field]) for row in rows)
   relative=num/den if den else None;absolute=max(abs(row[1+field]-reference[row[0]][field]) for row in rows)
   passed=relative<=gate if relative is not None else absolute<1e-10;check(passed,'unchanged10percent uniform-control response gate')
   metrics.append(dict(field=['gas_support','receiving_solid','second_solid'][field],relative_l1_response_error=relative,max_absolute_error_k=absolute,gate=.10,pass_gate=passed))
  for row in rows:check(abs(row[4]+row[5])<1e-8,'independent equal gas debit/received Q')
  controls.append(dict(nz=case['nz'],window=case['window'],scenario=case['scenario'],response=metrics))
 fine=next(c for c in native['cases'] if c['nz']==64);coarse=next(c for c in native['cases'] if c['nz']==32 and c['window']==20 and c['scenario']==0)
 spatial=max(abs(x-y) for left,right in zip(coarse['rows'],fine['rows']) for x,y in zip(left[1:4],right[1:4]));check(spatial<1e-4,'fixed support subdivision control')
 report=dict(status='passed: configured receiver and weak300K reference controls qualified',checks=checks,native_checks=native['checks'],solid=solid,uniform_controls=controls,spatial_difference_k=spatial,weak300k_regression=weak,weak300k_oracles=weak_errors,historical_fire_fluid_arrival=dict(gate=.10,far_history_relative=.069554,early_near_history_relative=.102681,combined_pass=False,meaning='historical coarse-dt evidence only; refined dt passes per separate owner handoff, not rerun here'),limits='No arrival,combustion,buoyancy,resolved convection,nonlinear wall,joint restart or calibrated-wall claim')
 (a.output/'native-controls.json').write_text(json.dumps(native,indent=2)+'\n');(a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(dict(status=report['status'],checks=checks,native_checks=native['checks'],spatial_difference_k=spatial,weak_core_status=weak['meaning'])))
if __name__=='__main__':main()
