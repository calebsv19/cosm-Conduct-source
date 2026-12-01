"""Independent Decimal mean/difference oracle; no C exchange formula reused."""
from decimal import Decimal as D, localcontext
from pathlib import Path
import math
import subprocess
import sys

binary = str(Path(sys.argv[1]).resolve())
count = 0
max_temp_error = 0.0
max_budget_error = 0.0

def run(v, steps=1, success=True):
    global count
    result = subprocess.run([binary, '--two-body', *map(str,v), str(steps)],
                            capture_output=True,text=True,timeout=10)
    count += 1
    if not success:
        assert result.returncode != 0 and not result.stdout, result
        return
    assert result.returncode == 0, (v,steps,result.stderr)
    return dict(line.split('=',1) for line in result.stdout.splitlines())

def check(v, steps=1):
    global max_temp_error,max_budget_error
    row=run(v,steps)
    with localcontext() as ctx:
        ctx.prec=70
        c0,c1,g,t0,t1,p0,p1,dt=map(lambda x:D(str(x)),v)
        time=dt*steps
        total=c0*t0+c1*t1+(p0+p1)*time
        if g == 0:
            expected=[t0+p0*time/c0,t1+p1*time/c1]
        else:
            rate=g*(1/c0+1/c1)
            steady_diff=(p0/c0-p1/c1)/rate
            diff=steady_diff+(t0-t1-steady_diff)*(-rate*time).exp()
            expected=[(total+c1*diff)/(c0+c1),(total-c0*diff)/(c0+c1)]
        for i in (0,1):
            actual=float(row[f'body{i}_final_k'])
            error=abs(actual-float(expected[i])); max_temp_error=max(max_temp_error,error)
            # ~450 eps relative per step with a small absolute floor; permits
            # repeated double rounding, while one-step oracle is much tighter.
            tolerance=2e-10+1e-13*max(1,abs(float(expected[i])))*steps
            assert error<=tolerance,(v,steps,i,actual,expected[i],error,tolerance)
        q0=float(row['body0_exchange_j']); q1=float(row['body1_exchange_j'])
        assert q0 == -q1
        initial=[float(row[f'body{i}_initial_j']) for i in (0,1)]
        final=[float(row[f'body{i}_final_j']) for i in (0,1)]
        external=[float(row[f'body{i}_external_j']) for i in (0,1)]
        assert math.isclose(float(row['source_j']),sum(max(x,0) for x in external),rel_tol=1e-14,abs_tol=1e-10)
        assert math.isclose(float(row['sink_j']),sum(max(-x,0) for x in external),rel_tol=1e-14,abs_tol=1e-10)
        assert float(row['boundary_exchange_j']) == 0
        budget=math.fsum(final)-math.fsum(initial)-math.fsum(external)
        scale=max(1,sum(map(abs,initial+final+external))+abs(q0)+abs(q1))
        assert abs(budget)<=256*sys.float_info.epsilon*scale*steps,(v,budget)
        for i,q in enumerate((q0,q1)):
            assert abs(final[i]-initial[i]-external[i]-q)<=256*sys.float_info.epsilon*scale*steps
        assert abs(float(row['balance_residual_j'])-budget)<=8*sys.float_info.epsilon*scale
        max_budget_error=max(max_budget_error,abs(budget))
    return row

cases=[
    [100,200,10,400,300,0,0,1],
    [100,200,10,300,400,0,0,1],
    [100,200,10,350,350,0,0,10],
    [100,200,10,400,300,0,0,1000],
    [100,200,0,400,300,50,-20,100],
    [100,200,10,400,300,50,25,10],
    [100,200,10,400,300,-20,50,10],
    [100,200,10,400,300,50,-50,10],
    [1,1,1e-12,1,1,1,2,1],
    [1e-6,1e12,1,400,300,0,0,1e-9],
    [1e12,1e-6,1,400,300,0,0,1e-9],
    [1,1,1e12,300,400,1e6,-1e6,1e6],
]
for case in cases: check(case)
for g in (0,1e-12,1e-6,0.01,10,1e6):
    for power in ((0,0),(10,20),(-10,20)):
        check([100,200,g,400,300,*power,10])
base=[100,200,10,400,300,50,-20,100]
one=check(base)
for n in (10,100,1000):
    split=check(base[:-1]+[base[-1]/n],n)
    for i in (0,1):
        assert math.isclose(float(one[f'body{i}_final_k']),float(split[f'body{i}_final_k']),rel_tol=1e-11,abs_tol=1e-9)
for index,value in ((0,0),(1,-1),(2,-1),(3,-1),(4,1000001),(5,'nan'),(6,'inf'),
                    (7,0),(7,'1e999'),(0,'0x1p0'),(0,' 100'),(7,'1junk')):
    invalid=base.copy(); invalid[index]=value; run(invalid,success=False)
for steps in (0,-1,100001,'1.5','1e2'):
    run(base,steps,success=False)
run([1,1,1,1,1,-10,11,20],success=False) # internal negative-temperature excursion
run([1,1,0,1,1,-2,0,1],success=False)  # endpoint negative
print(f'PASS two-body: {count} oracle/split/admission cases; max temperature error={max_temp_error:.6g} K; max budget residual={max_budget_error:.6g} J')
