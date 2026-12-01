"""Independent affine enthalpy, contact-resistance and nonlinear energy-state oracles."""
from pathlib import Path
import json,math,os,subprocess,sys,tempfile
binary=str(Path(sys.argv[1]).resolve());cases=0;budget_max=0.0;temperature_error=0.0

def payload(cells,dt,steps,left=('insulated',0),right=('insulated',0),right_contact=0):
    return (f'thermal-material-rod-v1 {len(cells)} 1 {dt} {steps} {left[0]} {left[1]} {right[0]} {right[1]}\n'+
            ''.join(' '.join(map(str,c))+'\n' for c in cells)+f'right_contact {right_contact}\n')

def hv(t,lo,hi,cv0,cv1):
    theta=t-lo;return cv0*theta+.5*(cv1-cv0)/(hi-lo)*theta*theta

def inverse(h,lo,hi,cv0,cv1):
    slope=(cv1-cv0)/(hi-lo)
    return lo+(h/cv0 if slope==0 else 2*h/(cv0+math.sqrt(cv0*cv0+2*slope*h)))

def execute(cells,dt,steps,left=('insulated',0),right=('insulated',0),right_contact=0,raw=None,success=True):
    global cases,budget_max
    with tempfile.TemporaryDirectory(prefix='thermal-ts3-fixture-') as rawdir:
        path=Path(rawdir)/'material.rod';path.write_text(payload(cells,dt,steps,left,right,right_contact) if raw is None else raw)
        p=subprocess.run([binary,'--material-rod',str(path)],capture_output=True,text=True,timeout=10)
    cases+=1
    if not success:
        assert p.returncode!=0 and not p.stdout,(p.returncode,p.stdout,p.stderr)
        return
    assert p.returncode==0,p.stderr
    r=dict(line.split('=',1) for line in p.stdout.splitlines());n=len(cells)
    assert 1<=int(r['max_iterations'])<=96
    initial=[float(r[f'cell{i}_initial_j']) for i in range(n)]
    final=[float(r[f'cell{i}_final_j']) for i in range(n)]
    external=[float(r[f'cell{i}_external_j']) for i in range(n)]
    face=[float(r[f'face{i}_transfer_j']) for i in range(n+1)]
    source=sum(max(x,0) for x in external);sink=sum(max(-x,0) for x in external)
    scale=max(1,sum(map(abs,initial+final+external+face)))
    tolerance=8192*sys.float_info.epsilon*scale*steps
    for i,c in enumerate(cells):
        t=float(r[f'cell{i}_final_k']);dx,lo,hi,c0,c1,k0,k1,_,_,_=c
        assert lo<=t<=hi
        assert abs(final[i]-dx*hv(t,lo,hi,c0,c1))<=8192*sys.float_info.epsilon*scale
        assert abs(final[i]-initial[i]-external[i]-face[i]+face[i+1])<=tolerance
        assert math.isclose(float(r[f'cell{i}_final_cv_j_per_m3_k']),c0+(c1-c0)*(t-lo)/(hi-lo),rel_tol=1e-13)
        assert math.isclose(float(r[f'cell{i}_final_conductivity_w_per_m_k']),k0+(k1-k0)*(t-lo)/(hi-lo),rel_tol=1e-13)
    residual=math.fsum(final)-math.fsum(initial)-source+sink-face[0]+face[-1]
    assert abs(residual)<=tolerance,(residual,tolerance)
    assert math.isclose(float(r['source_j']),source,rel_tol=1e-12,abs_tol=1e-10)
    assert math.isclose(float(r['sink_j']),sink,rel_tol=1e-12,abs_tol=1e-10)
    budget_max=max(budget_max,abs(residual));return r

# Isolated prescribed heating/cooling: exact enthalpy and independent quadratic inverse.
for cv0,cv1 in ((2,6),(6,2),(3,3)):
    for t in (250,260,300,400,440,450):
        for p in (-1,0,1):
            if (t==250 and p<0) or (t==450 and p>0):continue
            c=(1,250,450,cv0,cv1,1,3,t,p,0)
            r=execute([c],.1,1)
            target=hv(t,250,450,cv0,cv1)+p*.1
            expected=inverse(target,250,450,cv0,cv1)
            error=abs(float(r['cell0_final_k'])-expected);temperature_error=max(temperature_error,error)
            assert error<1e-8

# Exact series resistance and contact temperature jump at a steady interface.
contact_errors=[]
for resistance in (0,.1,1,1000):
    q=100/(1+resistance);temps=(400-q*.25,300+q*.25)
    cells=[(.5,250,450,2,4,1,1,temps[0],0,0),(.5,250,450,2,4,1,1,temps[1],0,resistance)]
    r=execute(cells,.1,1,('temperature',400),('temperature',300))
    error=max(abs(float(r[f'cell{i}_final_k'])-temps[i]) for i in (0,1));assert error<1e-8
    for i in range(3):assert abs(float(r[f'face{i}_transfer_j'])/.1-q)<1e-8
    jump=(float(r['cell0_final_k'])-q*.25)-(float(r['cell1_final_k'])+q*.25)
    assert abs(jump-q*resistance)<1e-8
    contact_errors.append(error)

# Constant laws/perfect contact reduce to the existing TS2 experiment.
cells=[(.5,0,1000,2,2,1,1,400,1,0),(.5,0,1000,2,2,1,1,300,-1,0)]
r=execute(cells,.01,20)
with tempfile.TemporaryDirectory(prefix='thermal-ts3-reduction-') as rawdir:
    path=Path(rawdir)/'constant.rod';path.write_text('thermal-rod-v1 2 1 0.01 20 insulated 0 insulated 0\n0.5 1 2 400 1\n0.5 1 2 300 -1\n')
    legacy=subprocess.run([binary,'--rod',str(path)],capture_output=True,text=True,check=True)
    prior=dict(line.split('=',1) for line in legacy.stdout.splitlines())
for i in range(2):assert abs(float(r[f'cell{i}_final_k'])-float(prior[f'cell{i}_final_k']))<1e-8

# Independent RK4 of one conserved energy coordinate, with analytic inverse.
cells=[(.5,250,450,2,6,1,3,300,0,0),(.5,250,450,2,6,1,3,400,0,.5)]
initial=[.5*hv(c[7],250,450,2,6) for c in cells];total=sum(initial)
def derivative(e):
    t0=inverse(e/.5,250,450,2,6);t1=inverse((total-e)/.5,250,450,2,6)
    k0=1+2*(t0-250)/200;k1=1+2*(t1-250)/200
    return (t1-t0)/(.25/k0+.5+.25/k1)
def rk4(dt):
    value=initial[0]
    for _ in range(round(1/dt)):
        a=derivative(value);b=derivative(value+dt*a/2);c=derivative(value+dt*b/2);d=derivative(value+dt*c)
        value+=dt*(a+2*b+2*c+d)/6
    return [inverse(value/.5,250,450,2,6),inverse((total-value)/.5,250,450,2,6)]
reference=rk4(1e-4);finer=rk4(5e-5)
assert max(abs(a-b) for a,b in zip(reference,finer))<1e-8
errors=[]
for dt in (.1,.05,.025,.0125):
    r=execute(cells,dt,round(1/dt))
    errors.append(max(abs(float(r[f'cell{i}_final_k'])-reference[i]) for i in (0,1)))
ratios=[a/b for a,b in zip(errors,errors[1:])]
assert all(x>=1.6 for x in ratios),(errors,ratios)
# Hot/cold reversal and mixed material/reference energy ownership.
execute([cells[0][:7]+(400,0,0),cells[1][:7]+(300,0,.5)],.01,10)
execute([(.5,200,500,3,7,1,2,300,5,0),(.5,250,450,4,2,2,1,400,-2,.2)],.01,10)
# Maximum count equilibrium and weak finite contact.
execute([(1/256,250,450,2,6,1,3,300,0,0)]*256,.1,1)
weak=execute([cells[0],cells[1][:-1]+(1e12,)],.1,1)
assert abs(float(weak['face1_transfer_j']))<1e-8
# Strict malformed input/property/contact/domain refusal and run atomic publication.
valid=payload([cells[0]],.1,1)
for raw in (valid.replace('thermal-material-rod-v1','unknown'),valid+'extra\n',valid.replace('right_contact','bad_contact'),valid.replace('right_contact 0','right_contact -1'),valid.split('right_contact')[0]):
    execute([],1,1,raw=raw,success=False)
for index,value in ((0,0),(1,-1),(2,250),(3,0),(4,-1),(5,0),(6,-1),(7,249),(9,-1),(9,'nan')):
    bad=list(cells[0]);bad[index]=value;execute([bad],.1,1,success=False)
execute([(1,250,450,2,6,1,3,300,-1e12,0)],1,1,success=False)
execute([(1,250,450,2,6,1,3,449.99,1,0)],.01,100,success=False)
report={'cases':cases,'max_isolated_temperature_error_k':temperature_error,'max_budget_residual_j':budget_max,
 'steady_contact_errors_k':contact_errors,'nonlinear_time_errors_k':errors,'nonlinear_time_ratios':ratios,
 'rk4_reference_temperatures_k':reference,'rk4_refinement_change_k':max(abs(a-b) for a,b in zip(reference,finer))}
if os.environ.get('THERMAL_MATERIAL_REPORT'):Path(os.environ['THERMAL_MATERIAL_REPORT']).write_text(json.dumps(report,indent=2)+'\n')
print('PASS material '+json.dumps(report))
