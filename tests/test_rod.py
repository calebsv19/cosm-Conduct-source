"""Steady resistance and independent diffusion-eigenmode/refinement qualification."""
from pathlib import Path
import json,math,os,subprocess,sys,tempfile
binary=str(Path(sys.argv[1]).resolve());cases=0;budget_max=0.0;oracle_max=0.0

def text(cells,dt,steps,left=('temperature',300),right=('temperature',300),area=1):
    return (f'thermal-rod-v1 {len(cells)} {area} {dt} {steps} {left[0]} {left[1]} {right[0]} {right[1]}\n'+
            ''.join(' '.join(map(str,cell))+'\n' for cell in cells))

def execute(payload,success=True):
    global cases,budget_max
    with tempfile.TemporaryDirectory(prefix='thermal-ts2-fixture-') as directory:
        path=Path(directory)/'model.rod';path.write_text(payload)
        p=subprocess.run([binary,'--rod',str(path)],capture_output=True,text=True,timeout=30)
    cases+=1
    if not success:
        assert p.returncode!=0 and not p.stdout,(p.returncode,p.stdout,p.stderr)
        return
    assert p.returncode==0,p.stderr
    r=dict(line.split('=',1) for line in p.stdout.splitlines())
    n=int(r['cells']);steps=int(r['steps']);energies=[]
    source=sum(max(float(r[f'cell{i}_external_j']),0) for i in range(n))
    sink=sum(max(-float(r[f'cell{i}_external_j']),0) for i in range(n))
    faces=[float(r[f'face{i}_transfer_j']) for i in range(n+1)]
    initial=[float(r[f'cell{i}_initial_j']) for i in range(n)]
    final=[float(r[f'cell{i}_final_j']) for i in range(n)]
    external=[float(r[f'cell{i}_external_j']) for i in range(n)]
    scale=max(1,sum(map(abs,initial+final+external+faces)))
    tolerance=4096*sys.float_info.epsilon*scale*steps
    for i in range(n):
        residual=final[i]-initial[i]-external[i]-faces[i]+faces[i+1]
        assert abs(residual)<=tolerance,(i,residual,tolerance)
    residual=math.fsum(final)-math.fsum(initial)-source+sink-faces[0]+faces[-1]
    assert abs(residual)<=tolerance,(residual,tolerance)
    assert abs(float(r['balance_residual_j'])-residual)<=tolerance
    assert math.isclose(float(r['source_j']),source,rel_tol=1e-11,abs_tol=1e-9)
    assert math.isclose(float(r['sink_j']),sink,rel_tol=1e-11,abs_tol=1e-9)
    assert float(r['left_boundary_into_j'])==faces[0]
    assert float(r['right_boundary_into_j'])==-faces[-1]
    budget_max=max(budget_max,abs(residual))
    return r

# Arbitrary-width homogeneous steady profile; interface and boundary half cells.
widths=[.1,.2,.3,.4];x=0;cells=[]
for w in widths:
    cells.append((w,1,1,400-100*(x+w/2),0));x+=w
r=execute(text(cells,.5,1,left=('temperature',400)))
for i,c in enumerate(cells):assert abs(float(r[f'cell{i}_final_k'])-c[3])<1e-8
for i in range(5):assert abs(float(r[f'face{i}_transfer_j'])/.5-100)<1e-8

# Layered-wall series resistance and interface temperature; exact steady states.
layered_errors=[]
for n in (4,8,16):
    cells=[];resistance=0
    for i in range(n):
        dx=1/n;k=1 if i<n//2 else .25
        center=400-40*(resistance+dx/(2*k))
        cells.append((dx,k,100,center,0));resistance+=dx/k
    assert abs(resistance-2.5)<1e-12
    r=execute(text(cells,.5,1,left=('temperature',400)))
    error=max(abs(float(r[f'cell{i}_final_k'])-cells[i][3]) for i in range(n))
    assert error<1e-8
    for i in range(n+1):assert abs(float(r[f'face{i}_transfer_j'])/.5-40)<1e-8
    layered_errors.append(error)

# Independent discrete eigenvalue of uniform FV operator. Compare its BE mode
# to C output, then compare continuous PDE cell-average sine with refinement.
def mode(n,dt,steps,insulated=False):
    global oracle_max
    dx=1/n;average=math.sin(math.pi*dx/2)/(math.pi*dx/2)
    trig=math.cos if insulated else math.sin
    cells=[(dx,1,1,300+10*average*trig(math.pi*(i+.5)/n),0) for i in range(n)]
    boundary=('insulated',0) if insulated else ('temperature',300)
    r=execute(text(cells,dt,steps,boundary,boundary))
    rate=4/dx**2*math.sin(math.pi/(2*n))**2
    factor=math.exp(-steps*math.log1p(dt*rate))
    discrete_error=0;pde_error=0;time_error=0
    for i in range(n):
        a=10*average*trig(math.pi*(i+.5)/n);actual=float(r[f'cell{i}_final_k'])
        discrete_error=max(discrete_error,abs(actual-(300+a*factor)))
        pde_error=max(pde_error,abs(actual-(300+a*math.exp(-math.pi**2*dt*steps))))
        time_error=max(time_error,abs(actual-(300+a*math.exp(-rate*dt*steps))))
    assert discrete_error<1e-8,(n,dt,steps,discrete_error)
    oracle_max=max(oracle_max,discrete_error)
    if insulated:
        assert float(r['left_boundary_into_j'])==float(r['right_boundary_into_j'])==0
        assert abs(float(r['final_total_j'])-float(r['initial_total_j']))<1e-8
    return pde_error,time_error
spatial=[mode(n,2e-6,50000)[0] for n in (8,16,32,64)]
for a,b in zip(spatial,spatial[1:]):assert a/b>=3,(spatial,a/b)
time=[mode(64,dt,round(.1/dt))[1] for dt in (.01,.005,.0025,.00125)]
for a,b in zip(time,time[1:]):assert a/b>=1.7,(time,a/b)
mode(32,.001,100,True)

# Insulated internal transfer + prescribed heat/cooling, including one-cell ends.
execute(text([(0.5,1,2,400,5),(.5,.25,3,300,-2)],.01,100,('insulated',0),('insulated',0)))
r=execute(text([(1,1,2,300,10)],.1,10,('insulated',0),('insulated',0)))
assert abs(float(r['cell0_final_k'])-305)<1e-10
# Maximum admitted cell count and equal-temperature invariant.
r=execute(text([(1/256,1,1,300,0)]*256,.1,1))
assert max(abs(float(r[f'cell{i}_final_k'])-300) for i in range(256))<1e-8
# A single cell with two reservoirs must admit both boundary terms.
r=execute(text([(1,1,2,350,0)],1,1,('temperature',400),('temperature',300)))
assert abs(float(r['cell0_final_k'])-350)<1e-10

valid=text([(1,1,1,300,0)],.1,1)
invalid=[valid.replace('thermal-rod-v1','unknown-v2'),valid.replace(' 1 1 0.1',' 257 1 0.1',1),
 valid.replace(' 0.1 ',' nan ',1),valid.replace('temperature','convection',1),
 valid.replace('1 1 1 300 0','0 1 1 300 0'),valid.replace('1 1 1 300 0','1 -1 1 300 0'),
 valid.replace('1 1 1 300 0','1 1 1 -1 0'),valid+'trailing\n',valid+'1 1 1 300 0\n',
 valid.replace('1 1 1 300 0','1 1 1 300 0 extra'),valid.splitlines()[0]+'\n',
 valid.replace('1 1 1 300 0','0x1p0 1 1 300 0')]
for payload in invalid:execute(payload,False)
execute(text([(1,1,1,1,-1e12)],1,1,('insulated',0),('insulated',0)),False)
report={'cases':cases,'max_discrete_oracle_error_k':oracle_max,'max_budget_residual_j':budget_max,
 'spatial_errors_k':spatial,'spatial_ratios':[a/b for a,b in zip(spatial,spatial[1:])],
 'temporal_errors_k':time,'temporal_ratios':[a/b for a,b in zip(time,time[1:])],
 'layered_steady_errors_k':layered_errors}
if os.environ.get('THERMAL_ROD_REPORT'):Path(os.environ['THERMAL_ROD_REPORT']).write_text(json.dumps(report,indent=2)+'\n')
print('PASS rod '+json.dumps(report))
