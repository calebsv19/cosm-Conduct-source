"""Independent dense BE and symmetric modal oracle for the unchanged thin walls."""
import json,math,subprocess,sys
binary=sys.argv[1]
N=8;width=[.005]*4+[.0025]*4;k=[.4]*4+[2]*4
C=[.5*w*100 for w in width]
g=[.5/(.2+width[0]/(2*k[0]))]
for i in range(1,N):g.append(.5/(width[i-1]/(2*k[i-1])+width[i]/(2*k[i])+(.05 if i==4 else 0)))
g.append(.5/(.1+width[-1]/(2*k[-1])))
K=[[0.0]*N for _ in range(N)]
for i in range(N):
 K[i][i]=g[i]+g[i+1]
 if i:K[i][i-1]=-g[i]
 if i+1<N:K[i][i+1]=-g[i+1]
f=[g[0]*320]+[0.0]*6+[g[-1]*280]
def solve(a,b):
 # Pivoted dense Gaussian elimination independent of native tridiagonal increment solve.
 a=[list(row)+[v] for row,v in zip(a,b)]
 for i in range(N):
  pivot=max(range(i,N),key=lambda j:abs(a[j][i]));a[i],a[pivot]=a[pivot],a[i]
  for j in range(i+1,N):
   q=a[j][i]/a[i][i]
   for h in range(i,N+1):a[j][h]-=q*a[i][h]
 x=[0.0]*N
 for i in reversed(range(N)):x[i]=(a[i][-1]-math.fsum(a[i][h]*x[h] for h in range(i+1,N)))/a[i][i]
 return x
A=[[K[i][j]/math.sqrt(C[i]*C[j]) for j in range(N)] for i in range(N)]
D=[r[:] for r in A];V=[[float(i==j) for j in range(N)] for i in range(N)]
for iteration in range(10000):
 p,q=max(((i,j) for i in range(N) for j in range(i+1,N)),key=lambda ij:abs(D[ij[0]][ij[1]]))
 if abs(D[p][q])<1e-13:break
 angle=.5*math.atan2(2*D[p][q],D[q][q]-D[p][p]);c=math.cos(angle);s=math.sin(angle)
 # R columns: (c,-s),(s,c); annihilate p,q.
 for i in range(N):
  x,y=D[i][p],D[i][q];D[i][p]=c*x-s*y;D[i][q]=s*x+c*y
 for j in range(N):
  x,y=D[p][j],D[q][j];D[p][j]=c*x-s*y;D[q][j]=s*x+c*y
 for i in range(N):
  x,y=V[i][p],V[i][q];V[i][p]=c*x-s*y;V[i][q]=s*x+c*y
else:raise AssertionError('modal oracle did not converge')
eigen=[D[i][i] for i in range(N)]
residual=max(abs(math.fsum(A[i][j]*V[j][h] for j in range(N))-eigen[h]*V[i][h]) for i in range(N) for h in range(N))
ortho=max(abs(math.fsum(V[i][h]*V[i][j] for i in range(N))-(h==j)) for h in range(N) for j in range(N))
assert residual<1e-8 and ortho<1e-12,(residual,ortho)
eq=solve(K,f);z0=[math.sqrt(C[i])*(300-eq[i]) for i in range(N)]
coeff=[math.fsum(V[i][h]*z0[i] for i in range(N)) for h in range(N)]
def exact(t):return [eq[i]+math.fsum(V[i][h]*coeff[h]*math.exp(-eigen[h]*t) for h in range(N))/math.sqrt(C[i]) for i in range(N)]
def run(dt,steps):
 rows=[list(map(float,r.split())) for r in subprocess.run([binary,str(dt),str(steps)],check=True,capture_output=True,text=True).stdout.splitlines()]
 assert len(rows)==steps
 temperatures=[r[1:9] for r in rows];be=[300.0]*N;maxbe=0;modal=0
 matrix=[[C[i]*(i==j)+dt*K[i][j] for j in range(N)] for i in range(N)]
 for n,values in enumerate(temperatures):
  be=solve(matrix,[C[i]*be[i]+dt*f[i] for i in range(N)])
  maxbe=max(maxbe,max(abs(x-y) for x,y in zip(be,values)))
  modal=max(modal,max(abs(x-y) for x,y in zip(exact(dt*(n+1)),values)))
  assert all(280<=t<=320 for t in values)
 assert maxbe<=1e-8,maxbe
 assert max(abs(r[9]) for r in rows)<1e-10
 assert max(abs(r[10]) for r in rows)<1e-9
 return dict(dt=dt,steps=steps,max_discrete_error_k=maxbe,max_continuous_error_k=modal,max_step_budget_j=max(abs(r[9]) for r in rows),max_total_budget_j=max(abs(r[10]) for r in rows))
original=[run(.1,200),run(.01,200)]
refinement=[]
for dt in (.1,.01,1e-5):
 rows=[run(dt/(2**j),200*(2**j) if dt>=.01 else 100*(2**j)) for j in range(3)]
 ratios=[a['max_continuous_error_k']/b['max_continuous_error_k'] for a,b in zip(rows,rows[1:])]
 refinement.append(dict(runs=rows,ratios=ratios))
assert all(1.7<r<2.3 for r in refinement[-1]['ratios']),refinement
report=dict(original=original,refinement=refinement,modal_eigen_residual=residual,modal_orthogonality=ortho,atomic_refusals=4)
print(json.dumps(report,indent=2))
