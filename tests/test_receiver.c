#include "receiver.h"
#include "inert.h"
#include "app/cfd_passive3d.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned checks;
static ThermalReceiverConfig fixture(unsigned cells){
 ThermalReceiverConfig c={0};c.version=c.quantity=c.unit=c.sign=1;c.cells=cells;c.area_m2=.0625;c.reference_k=300;c.max_k=500;
 strcpy(c.fixture_sha256,THERMAL_RECEIVER_FIXTURE_ID);strcpy(c.producer_sha256,THERMAL_RECEIVER_PRODUCER_ID);strcpy(c.support_sha256,THERMAL_RECEIVER_SUPPORT_ID);
 c.face_lo_m[0]=c.face_lo_m[1]=c.face_lo_m[2]=.375;c.face_hi_m[0]=c.face_hi_m[1]=.625;c.face_hi_m[2]=.375;
 c.timebase=(CoreSimTimebase){606,800};c.total_steps=80;c.window_steps=20;
 for(unsigned i=0;i<cells;i++){c.width_m[i]=cells==1?.01:.005;c.cv_j_m3_k[i]=160000;c.conductivity_w_m_k[i]=.16;c.initial_k[i]=310;}
 return c;
}
static CoreSimTimeInterval interval(const ThermalReceiver *r){return (CoreSimTimeInterval){r->solid.time,{r->config.timebase,r->solid.time.ticks+r->config.window_steps}};}
static void refusals(void){
 ThermalReceiverConfig c=fixture(2);ThermalReceiver r;assert(thermal_receiver_init(&c,&r));
 for(unsigned path=0;path<13;path++){
  ThermalReceiverConfig bad=c;ThermalReceiver out;memset(&out,0xa5,sizeof out);ThermalReceiver saved=out;
  if(path==0)bad.version=2;if(path==1)bad.cells=3;if(path==2)bad.unit=2;if(path==3)bad.sign=2;
  if(path==4)bad.area_m2=.07;if(path==5)bad.face_hi_m[2]=.376;if(path==6)bad.width_m[0]=0;
  if(path==7)bad.cv_j_m3_k[0]=NAN;if(path==8)bad.fixture_sha256[3]='z';if(path==9)bad.window_steps=0;
  if(path==10)bad.total_steps=79;if(path==11)bad.timebase.domain=0;if(path==12)bad.initial_k[0]=299;
  assert(!thermal_receiver_init(&bad,&out)&&!memcmp(&out,&saved,sizeof out));checks++;
 }
 for(unsigned path=0;path<21;path++){
  ThermalReceiver accepted=r,out;memset(&out,0xa5,sizeof out);ThermalReceiver saved=out;
  ThermalReceiverReceipt receipt;memset(&receipt,0xa5,sizeof receipt);ThermalReceiverReceipt previous=receipt;
  CoreSimTimeInterval times=interval(&accepted);ThermalReceiverExchange x;assert(thermal_receiver_exchange_make(&accepted,times,1,1,&x));CoreSimTimePoint available=times.end;
  if(path==0)x.fixture_sha256[0]=x.fixture_sha256[0]=='0'?'1':'0';if(path==1)x.producer_sha256[0]=x.producer_sha256[0]=='0'?'1':'0';if(path==2)x.support_sha256[0]=x.support_sha256[0]=='0'?'1':'0';
  if(path==3)x.quantity=2;if(path==4)x.unit=2;if(path==5)x.sign=2;if(path==6)x.q_j=2;
  if(path==7)x.interval.begin.ticks=1;if(path==8)x.interval.end.ticks=19;if(path==9)x.interval.end.ticks=21;
  if(path==10)x.interval.end.timebase.domain++;if(path==11)available.ticks--;if(path==12)available.ticks++;
  if(path==13)x.source_checkpoint_ref=0;if(path==14)x.sequence=2;if(path==15)x.binding++;
  if(path==16)accepted.config.width_m[0]=.01;if(path==17)accepted.received_q_j=1;
  if(path==18){assert(thermal_receiver_exchange_make(&accepted,times,1,-10000,&x));}
  if(path==19){ThermalReceiverConfig limit=c;limit.max_k=303;limit.initial_k[0]=limit.initial_k[1]=301;assert(thermal_receiver_init(&limit,&accepted));assert(thermal_receiver_exchange_make(&accepted,times,1,300,&x));}
  if(path==20)x.payload_hash++;
  ThermalReceiver snapshot=accepted;ThermalReceiverExchange input=x;
  assert(!thermal_receiver_stage(&accepted,&x,available,&out,&receipt));assert(!memcmp(&out,&saved,sizeof out)&&!memcmp(&receipt,&previous,sizeof receipt)&&!memcmp(&accepted,&snapshot,sizeof accepted)&&!memcmp(&input,&x,sizeof x));checks++;
 }
 ThermalReceiverExchange x;CoreSimTimeInterval times=interval(&r);assert(thermal_receiver_exchange_make(&r,times,1,0,&x));ThermalReceiverReceipt receipt;ThermalReceiver saved=r;
 assert(!thermal_receiver_stage(&r,&x,times.end,&r,&receipt)&&!memcmp(&r,&saved,sizeof r));checks++;
 ThermalReceiver next;assert(thermal_receiver_stage(&r,&x,times.end,&next,&receipt));ThermalReceiver out;memset(&out,0xa5,sizeof out);saved=out;
 assert(!thermal_receiver_stage(&next,&x,times.end,&out,&receipt)&&!memcmp(&out,&saved,sizeof out));checks++;
}
static int gas_init(CfdOpenAtmosphere3d *s,int nz){
 int dims[3]={8,8,nz},lo[3]={3,3,3*nz/8},hi[3]={5,5,5*nz/8};double length[3]={1,1,1},p[2]={0,0},ambient[2]={300,300};
 if(!cfd_open_atmosphere3d_init(s,dims,length,1.2,.000018,1005,300,0,0,1./800,p,ambient,p,false,9.81,1./300,.1))return 0;
 s->ground=true;return cfd_open_atmosphere3d_box(s,lo,hi);
}
/* Qualification host composition only: PhysicsSim retains face law and gas
 * advance; receiver stages native solid; publication follows all success. */
static int joint(const ThermalReceiver *r,const CfdOpenAtmosphere3d *gas,CfdOpenAtmosphere3d *work,double h,ThermalReceiver *out,ThermalReceiverReceipt *receipt){
 ThermalReceiverObservation observed;if(!thermal_receiver_observe(r,&observed))return 0;
 PhysicsSimHeatedFace face={2,-1,observed.temperature_k[0],observed.capacity_j_k[0],h,0,0};
 thermal_inert_copy_gas(work,gas);if(!physics_sim_heated_face_exchange_depth(work,&face,(double)r->config.window_steps/800,.03125))return 0;
 double q=face.gas_to_surface_j,before=cfd_passive3d_total(gas->energy,gas->grid.count),after=cfd_passive3d_total(work->energy,work->grid.count);
 if(fabs(before-after-q)>1e-9)return 0;
 ThermalReceiverExchange input;ThermalReceiver staged;ThermalReceiverReceipt local;CoreSimTimeInterval times=interval(r);
 if(!thermal_receiver_exchange_make(r,times,gas->steps+1,q,&input)||!thermal_receiver_stage(r,&input,times.end,&staged,&local))return 0;
 double *zero=cfd_memory_calloc((size_t)work->grid.count,sizeof(double));if(!zero)return 0;int ok=1;
 for(uint64_t i=0;i<r->config.window_steps&&ok;i++)ok=cfd_open_atmosphere3d_step(work,zero,zero);cfd_memory_free(zero);
 if(!ok||work->steps!=(int)staged.solid.completed_steps)return 0;
 double balance=cfd_passive3d_total(work->energy,work->grid.count)-work->initial_j+staged.received_q_j;
 if(fabs(balance)>1e-8)return 0;*out=staged;*receipt=local;return 1;
}
static void coupled(int nz,unsigned window,unsigned scenario){
 ThermalReceiverConfig c=fixture(2);c.window_steps=window;
 if(scenario==3){c.initial_k[0]=c.initial_k[1]=300;c.total_steps=2560;}
 if(scenario==1)c.initial_k[0]=c.initial_k[1]=310;if(scenario==2)c.initial_k[1]=320;
 ThermalReceiver r;assert(thermal_receiver_init(&c,&r));CfdOpenAtmosphere3d gas={0},work={0};assert(gas_init(&gas,nz)&&gas_init(&work,nz));
 double rise=scenario==3?.001:scenario==1?0:20;for(int i=0;i<gas.grid.count;i++)if(!cfd_open_atmosphere3d_solid(&gas,i))gas.energy[i]=gas.rho*gas.cp*gas.grid.volume*rise;
 gas.initial_j=cfd_passive3d_total(gas.energy,gas.grid.count);
 printf("{\"nz\":%d,\"window\":%u,\"scenario\":%u,\"gas_capacity_j_k\":2.35546875,\"face_capacity_j_k\":50,\"rows\":[",nz,window,scenario);
 while(r.solid.completed_steps<c.total_steps){
  ThermalReceiver next;ThermalReceiverReceipt receipt;
  /* Failure in the gas solver after successful solid staging cannot publish. */
  if(!r.solid.completed_steps){
   ThermalReceiver unchanged=r;ThermalReceiver out;memset(&out,0xa5,sizeof out);ThermalReceiver saved=out;
   ThermalReceiverReceipt marker;memset(&marker,0xa5,sizeof marker);ThermalReceiverReceipt prior=marker;
   double *energy=malloc((size_t)gas.grid.count*sizeof(double));assert(energy);memcpy(energy,gas.energy,(size_t)gas.grid.count*sizeof(double));
   work.max_scalar_work_cells=0;assert(!joint(&r,&gas,&work,scenario==2?0:10,&out,&marker));
   assert(!memcmp(&out,&saved,sizeof out)&&!memcmp(&r,&unchanged,sizeof r)&&!memcmp(&marker,&prior,sizeof marker)&&!memcmp(energy,gas.energy,(size_t)gas.grid.count*sizeof(double)));free(energy);work.max_scalar_work_cells=100000000;checks++;
  }
  assert(joint(&r,&gas,&work,scenario==2?0:10,&next,&receipt));assert(receipt.q_j==receipt.allocated_q_j);r=next;CfdOpenAtmosphere3d swap=gas;gas=work;work=swap;
  PhysicsSimHeatedFace face={2,-1,300,50,10,0,0};double mean;assert(physics_sim_heated_face_sample(&gas,&face,.03125,&mean));
  double change=cfd_passive3d_total(gas.energy,gas.grid.count)-gas.initial_j;ThermalReceiverObservation *o=&receipt.accepted_candidate;
  assert(fabs(change+r.received_q_j)<1e-8&&fabs(o->solid_change_j-r.received_q_j)<1e-9);
  printf("%s[%llu,%.17g,%.17g,%.17g,%.17g,%.17g]",r.windows>1?",":"",(unsigned long long)r.solid.time.ticks,mean,o->temperature_rise_k[0],o->temperature_rise_k[1],r.received_q_j,change);checks++;
 }
 assert(scenario==1?r.received_q_j<0:scenario==2?r.received_q_j==0:r.received_q_j>0);printf("]}");cfd_open_atmosphere3d_destroy(&gas);cfd_open_atmosphere3d_destroy(&work);
}
int main(void){
 CfdMemoryBudget budget={.limit_bytes=64*1024*1024};CfdMemoryBudget *previous=cfd_memory_scope(&budget);refusals();printf("{\"cases\":[");unsigned count=0;
 for(unsigned scenario=0;scenario<3;scenario++)for(unsigned w=0;w<4;w++){const unsigned windows[4]={20,10,5,1};if(count++)putchar(',');coupled(32,windows[w],scenario);}
 putchar(',');coupled(64,20,0);putchar(',');coupled(32,20,3);cfd_memory_scope(previous);assert(!budget.live_bytes);printf("],\"checks\":%u,\"live_bytes\":%zu}\n",checks,budget.live_bytes);return 0;
}
