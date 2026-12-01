"""Independent high-precision energy-mode checks, with no absolute signal floor."""
from decimal import Decimal as D, localcontext
import json, subprocess, sys
p=subprocess.run([sys.argv[1]],capture_output=True,text=True,check=True)
data=json.loads(p.stdout)
checks=0;results=[]
with localcontext() as context:
 context.prec=80
 dt=D(1)/1600
 for case in data['cases']:
  mode=case['mode'];amplitude=D.from_float(case['amplitude_w']);C0=D(50);C1=D(100 if mode==7 else 50);G=D(8)/3 if mode==7 else D(2)
  a=dt*G/C0;b=dt*G/C1;front=amplitude if mode==6 else D(0);back=D(0)
  for n in range(5120):
   p0=D(0) if mode in (4,6) else amplitude;p1=amplitude if mode==4 else D(0)
   if mode==5:p0=amplitude if n<2048 else D(0) if n<4096 else -amplitude/4
   x=front+dt*p0;y=back+dt*p1
   front,back=((1+b)*x+b*y)/(1+a+b),(a*x+(1+a)*y)/(1+a+b)
  errors=[]
  for field,expected in [('front_j',front),('back_j',back)]:
   actual=D.from_float(case[field]);assert expected>0 and actual>0,(mode,field,actual,expected)
   relative=abs(actual/expected-1);assert relative<D('1e-9'),(mode,field,relative);errors.append(float(relative));checks+=1
  assert case['max_cell_relative_error']<1e-9 and case['max_balance_relative']<1e-10;checks+=2
  results.append(dict(mode=mode,front_reference_j=str(front),back_reference_j=str(back),max_final_cell_relative_error=max(errors)))
assert data['distribution_steps']==40960 and data['range_refusals']==8
print(json.dumps(dict(status='passed',checks=checks,distribution_steps=data['distribution_steps'],range_refusals=8,decimal_precision=80,cases=results,native=data),indent=2))
