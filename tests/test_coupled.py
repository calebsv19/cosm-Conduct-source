"""Independent TS5 driver parity, energy/refinement and bounded replay admission."""
import json,math,os,subprocess,sys,tempfile
from pathlib import Path
runner,original=sys.argv[1:3]
checks=0

def run(binary,grid=8,rate=400,window=10,scenario='hot',extra=()):
    global checks
    p=subprocess.run([binary,'inert-robin-v1',str(grid),str(rate),str(window),scenario,*extra],capture_output=True,text=True,timeout=60)
    assert p.returncode==0,(p.returncode,p.stderr);checks+=1
    return json.loads(p.stdout)

def delta(a,b):
    fine={row[0]:row for row in b['history']}
    return max(abs(x-y) for row in a['history'] for x,y in zip(row[1:4],fine[row[0]][1:4]))

def reference(t,cold):
    x,y,z=(0,50,30) if cold else (50,0,20)
    m=(x+y+z)/3;a=(x-z)/2;b=(x+z-2*y)/6
    return [m+a*math.exp(-t)+b*math.exp(-3*t),m-2*b*math.exp(-3*t),m-a*math.exp(-t)+b*math.exp(-3*t)]

def error(result):
    return max(abs(v-e) for row in result['history'] for v,e in zip(row[1:4],reference(row[0]/result['rate'],result['scenario']=='cold')))

residual=0
for grid in (8,16):
    for scenario in ('hot','cold','zero','affine','diffuse'):
        a=run(runner,grid=grid,scenario=scenario);b=run(original,grid=grid,scenario=scenario)
        assert len(a['history'])==len(b['history'])
        for x,y in zip(a['history'],b['history']):
            assert x[0]==y[0] and x[4]==y[4]
            assert [300+v for v in x[1:4]]==[300+v for v in y[1:4]],(x,y)
        for key in ('gas_change_j','solid_change_j','transfer_j'):assert a[key]==b[key],key
        scale=max(1,abs(a['gas_change_j'])+abs(a['solid_change_j'])+abs(a['transfer_j']))
        tol=8192*sys.float_info.epsilon*scale*a['rate']
        residual=max(residual,abs(a['gas_change_j']+a['solid_change_j']))
        assert abs(a['gas_change_j']+a['transfer_j'])<tol and abs(a['solid_change_j']-a['transfer_j'])<tol
        if scenario=='zero':assert a['transfer_j']==a['gas_change_j']==0
        if scenario=='cold':assert a['transfer_j']<0
        if scenario=='hot':assert a['transfer_j']>0

windows=[run(runner,window=w) for w in (40,20,10,5,1)]
changes=[delta(a,b) for a,b in zip(windows[:3],windows[1:4])]
assert all(1.5<a/b<3 for a,b in zip(changes,changes[1:]))
errors=[error(a) for a in windows];assert all(b<a for a,b in zip(errors,errors[1:]))
thermal=[run(runner,rate=rate,window=1) for rate in (200,400,800)]
thermal_errors=[error(a) for a in thermal];assert all(1.8<a/b<2.2 for a,b in zip(thermal_errors,thermal_errors[1:]))
spatial=delta(run(runner,grid=8),run(runner,grid=16));assert spatial<50e-6

with tempfile.TemporaryDirectory(prefix='ts7-results-') as temp:
    directory=Path(temp)/'result';a=run(runner,extra=('--export',str(directory)))
    p=subprocess.run([runner,'--replay',str(directory)],capture_output=True,text=True);assert p.returncode==0 and json.loads(p.stdout)==a;checks+=1
    b=subprocess.run([runner,'inert-robin-v1','8','400','10','hot','--export',str(directory)],capture_output=True);assert b.returncode!=0;checks+=1
    link=Path(temp)/'linked';link.symlink_to(directory,target_is_directory=True)
    assert subprocess.run([runner,'--replay',str(link)],capture_output=True).returncode!=0;checks+=1
    file=directory/'result.txt';original_bytes=file.read_bytes()
    def rehash(body):
        h=14695981039346656037
        for v in body:h=((h^v)*1099511628211)&((1<<64)-1)
        return body+f'checksum {h:016x}\n'.encode()
    body=original_bytes[:-26];lines=body.splitlines(keepends=True)
    nan_lines=lines.copy();values=nan_lines[2].split();values[1]=b'nan';nan_lines[2]=b' '.join(values)+b'\n'
    invalid=[original_bytes[:-5],original_bytes+b'extra',original_bytes.replace(b'observations-only',b'checkpoint-state'),rehash(body.replace(b'result-v1',b'result-v2')),rehash(b''.join(nan_lines)),rehash(body.replace(b'trace 8 400 10 0 41',b'trace 8 400 10 0 9999')),rehash(body.replace(b'trace 8 400 10',b'trace 7 400 10'))]
    for payload in invalid:
        file.write_bytes(payload);assert subprocess.run([runner,'--replay',str(directory)],capture_output=True).returncode!=0;checks+=1
    file.write_bytes(original_bytes);file.rename(directory/'real-result');file.symlink_to(directory/'real-result')
    assert subprocess.run([runner,'--replay',str(directory)],capture_output=True).returncode!=0;checks+=1
    file.unlink();(directory/'real-result').rename(file)
    assert subprocess.run([runner,'--replay',str(directory)],capture_output=True).returncode==0;checks+=1
for args in [('foreign',8,400,10,'hot'),('inert-robin-v1',7,400,10,'hot'),('inert-robin-v1',8,400,3,'hot'),('inert-robin-v1',8,400,10,'burning')]:
    assert subprocess.run([runner,*map(str,args)],capture_output=True).returncode==2;checks+=1
report={'cli_checks':checks,'original_driver_scenarios':10,'window_changes_k':changes,'window_reference_errors_k':errors,'thermal_reference_errors_k':thermal_errors,'spatial_difference_k':spatial,'maximum_joint_closure_j':residual}
if os.getenv('THERMAL_TS7_RESULT'):Path(os.environ['THERMAL_TS7_RESULT']).write_text(json.dumps(report,indent=2)+'\n')
print('PASS TS7',json.dumps(report))
