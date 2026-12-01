"""Independent closed-form/refinement and native conservation admission proof."""
import json,math,os,subprocess,sys
binary=sys.argv[1]
checks=0
results=[]
def run(n=8,rate=200,window=5,scenario='hot'):
 global checks
 p=subprocess.run([binary,'inert-robin-v1',str(n),str(rate),str(window),scenario],capture_output=True,text=True,timeout=45)
 assert p.returncode==0,(p.stderr,p.stdout[-300:]);r=json.loads(p.stdout);checks+=1
 if scenario=='refusals':assert r=={'refusal_paths':8,'accepted_unchanged':True};return r
 assert r['gas_steps']==rate and r['exact_time']=='1/1' and r['live_bytes']==0
 assert r['support_capacity_j_k']==1 and r['support_cells']==8*(n//8)**3
 assert r['boundary_in_j']==r['boundary_out_j']==0
 scale=max(1,abs(r['gas_change_j'])+abs(r['solid_change_j'])+abs(r['transfer_j']))
 tol=8192*sys.float_info.epsilon*scale*rate
 assert abs(r['gas_change_j']+r['transfer_j'])<tol
 assert abs(r['solid_change_j']-r['transfer_j'])<tol
 assert r['max_mapping_residual_j']<tol and r['max_joint_residual_j']<tol
 assert r['max_time_residual_j']<32*sys.float_info.epsilon*scale
 assert [h[0] for h in r['history']]==list(range(window,rate+1,window))
 assert all(all(math.isfinite(x) for x in h) for h in r['history'])
 return r

def reference(t,cold=False):
 # Three unit capacities, Ggas=Gsolid=1 W/K. Eigenvalues 0,-1,-3.
 # Eigenvectors (1,1,1),(1,0,-1),(1,-2,1); independent of the stepping code.
 values=[50,0,20] if not cold else [0,50,30]
 mean=sum(values)/3;a=(values[0]-values[2])/2;b=(values[0]+values[2]-2*values[1])/6
 return [mean+a*math.exp(-t)+b*math.exp(-3*t),mean-2*b*math.exp(-3*t),mean-a*math.exp(-t)+b*math.exp(-3*t)]
def error(r):return max(abs(v-e) for h in r['history'] for v,e in zip(h[1:4],reference(h[0]/r['rate'],r['scenario']=='cold')))
def delta(a,b):
 lookup={h[0]*a['rate']//b['rate']:h for h in b['history']}
 return max(abs(x-y) for h in a['history'] for x,y in zip(h[1:4],lookup[h[0]][1:4]))

# Predeclared gates: roundoff-scaled conservation, decreasing splitting/history
# error as windows halve, and first-order native thermal dt refinement. Spatial
# subdivision of fixed Robin support is within 1e-6 of the 50 K driving scale at
# a 25 ms window; it has finite pair-order splitting error, not bitwise equality.
window_runs=[run(rate=400,window=w) for w in (40,20,10,5,1)]
window_changes=[delta(a,b) for a,b in zip(window_runs[:3],window_runs[1:4])]
assert all(b<a for a,b in zip(window_changes,window_changes[1:])),window_changes
assert all(1.5<a/b<3 for a,b in zip(window_changes,window_changes[1:])),window_changes
reference_errors=[error(r) for r in window_runs]
assert all(b<a for a,b in zip(reference_errors,reference_errors[1:])),reference_errors
thermal_runs=[run(rate=rate,window=1) for rate in (200,400,800)]
thermal_errors=[error(r) for r in thermal_runs]
assert all(1.8<a/b<2.2 for a,b in zip(thermal_errors,thermal_errors[1:])),thermal_errors
for r in (window_runs[-1],thermal_runs[-1]):assert error(r)<.04

spatial=[]
for scenario in ('hot','cold','affine'):
 coarse=run(n=8,window=5,scenario=scenario);fine=run(n=16,window=5,scenario=scenario)
 difference=delta(coarse,fine)
 assert difference<50e-6,(scenario,difference)
 assert abs(coarse['transfer_j']-fine['transfer_j'])<50e-6
 spatial.append({'scenario':scenario,'max_common_history_difference_k':difference,'transfer_difference_j':abs(coarse['transfer_j']-fine['transfer_j'])})
 if scenario=='cold':assert coarse['transfer_j']<0
 else:assert coarse['transfer_j']>0
coarse=run(n=8,window=20);fine=run(n=16,window=20)
coarse2=run(n=8,window=10);fine2=run(n=16,window=10)
assert delta(coarse,fine)>3*delta(coarse2,fine2) # Pair subdivision splitting decreases quadratically.
zero=run(scenario='zero');assert zero['transfer_j']==zero['gas_change_j']==0 and abs(zero['solid_change_j'])<1e-11
# Physical gas diffusion is activated separately: joint and boundary budgets
# remain closed. Its history has no three-lump analytic reference.
diffuse=run(scenario='diffuse');assert abs(diffuse['transfer_j']-thermal_runs[0]['transfer_j'])>.01
refusals=run(window=20,scenario='refusals')
for args in [('foreign',8,200,5,'hot'),('inert-robin-v1',7,200,5,'hot'),('inert-robin-v1',8,201,5,'hot'),('inert-robin-v1',8,200,3,'hot'),('inert-robin-v1',8,200,5,'burning')]:
 p=subprocess.run([binary]+list(map(str,args)),capture_output=True,text=True);assert p.returncode==2 and not p.stdout;checks+=1
report={'cli_runs':checks,'native_refusal_paths':8,'window_seconds':[r['window_steps']/r['rate'] for r in window_runs],
 'window_history_changes_k':window_changes,'window_analytic_history_errors_k':reference_errors,'thermal_dt_seconds':[1/r['rate'] for r in thermal_runs],
 'thermal_analytic_history_errors_k':thermal_errors,'spatial_fixed_support':spatial,'max_joint_residual_j':max(r['max_joint_residual_j'] for r in window_runs+thermal_runs+[diffuse]),
 'diffusive_transfer_j':diffuse['transfer_j'],'example_final':window_runs[2]['history'][-1],'closed_form':'eigenvalues 0,-1,-3; three unit capacities and two unit conductances'}
if os.environ.get('THERMAL_INERT_RESULT'):open(os.environ['THERMAL_INERT_RESULT'],'w').write(json.dumps(report,indent=2)+'\n')
print('PASS inert',json.dumps(report))
