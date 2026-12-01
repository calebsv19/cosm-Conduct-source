#include "runner.h"
#include "inert.h"
#include "app/cfd_passive3d.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifndef THERMAL_INERT_PROVENANCE
#define THERMAL_INERT_PROVENANCE "unbound-development"
#endif
struct ThermalCoupledRunner {
 CfdOpenAtmosphere3d gas,work;
 ThermalSimParticipantPlan plan;ThermalSimParticipantState solid;
 PhysicsSimHeatedFace face;ThermalCoupledTrace trace;
};
static int init_gas(CfdOpenAtmosphere3d *s,int n,double dt,int diffuse) {
    int dims[3]={n,n,n},lo[3]={3*n/8,3*n/8,3*n/8},hi[3]={5*n/8,5*n/8,5*n/8};
    double length[3]={1,1,1},p[2]={0,0},ambient[2]={300,300};
    if(!cfd_open_atmosphere3d_init(s,dims,length,1,.000018,64,300,diffuse?.25:0,0,dt,p,ambient,p,false,9.81,1./300,.1))return 0;
    s->ground=true;return cfd_open_atmosphere3d_box(s,lo,hi);
}
static int setup_plan(ThermalSimParticipantPlan *p,unsigned rate,int cold) {
    memset(p,0,sizeof(*p));p->version=p->profile=1;p->timebase=(CoreSimTimebase){505,rate};
    p->step_seconds=(CoreSimTimeRatio){1,rate};p->step_ticks=1;p->total_steps=rate;
    p->model.count=2;p->model.area_m2=.0625;
    for(int i=0;i<2;i++){p->model.width_m[i]=.25;p->model.material[i]=(CoreThermalMaterial){300,500,64,64,4,4};}
    p->initial_k[0]=cold?350:300;p->initial_k[1]=cold?330:320;return 1;
}

int thermal_coupled_config_valid(ThermalCoupledConfig c) {
 return (c.grid==8||c.grid==16)&&(c.rate==200||c.rate==400||c.rate==800)&&c.window&&c.window<=100&&c.rate%c.window==0&&c.scenario<=4;
}
ThermalCoupledRunner *thermal_coupled_create(ThermalCoupledConfig c) {
 if(!thermal_coupled_config_valid(c))return NULL;
 ThermalCoupledRunner *r=calloc(1,sizeof(*r));if(!r)return NULL;
 r->trace.config=c;strncpy(r->trace.provenance,THERMAL_INERT_PROVENANCE,64);
 setup_plan(&r->plan,c.rate,c.scenario==1);
 if(!init_gas(&r->gas,(int)c.grid,1./c.rate,c.scenario==4)||!init_gas(&r->work,(int)c.grid,1./c.rate,c.scenario==4)||thermal_sim_participant_init(&r->plan,&r->solid)){thermal_coupled_destroy(r);return NULL;}
 double capacity=r->gas.rho*r->gas.cp*r->gas.grid.volume;
 for(int q=0;q<r->gas.grid.count;q++)if(!cfd_open_atmosphere3d_solid(&r->gas,q)){
  double rise=c.scenario==1?0:50;
  if(c.scenario==3){double x=((q%(int)c.grid)+.5)/c.grid,y=((q/(int)c.grid%(int)c.grid)+.5)/c.grid;rise=50+20*(x-.5)+10*(y-.5);}
  r->gas.energy[q]=capacity*rise;
 }
 r->gas.initial_j=cfd_passive3d_total(r->gas.energy,r->gas.grid.count);
 r->face=(PhysicsSimHeatedFace){2,-1,r->plan.initial_k[0],1,c.scenario==2?0:16,0,0};
 ThermalCoupledSample *s=&r->trace.samples[0];double rise;
 if(!physics_sim_heated_face_sample(&r->gas,&r->face,.25,&rise)){thermal_coupled_destroy(r);return NULL;}
 s->temperature_k[0]=300+rise;s->temperature_k[1]=r->plan.initial_k[0];s->temperature_k[2]=r->plan.initial_k[1];r->trace.count=1;
 return r;
}
void thermal_coupled_destroy(ThermalCoupledRunner *r){if(r){cfd_open_atmosphere3d_destroy(&r->gas);cfd_open_atmosphere3d_destroy(&r->work);free(r);}}
const ThermalCoupledTrace *thermal_coupled_trace(const ThermalCoupledRunner *r){return r?&r->trace:NULL;}
int thermal_coupled_complete(const ThermalCoupledTrace *t){return t&&thermal_coupled_config_valid(t->config)&&t->count&&t->count<=THERMAL_COUPLED_SAMPLES&&t->samples[t->count-1].tick==t->config.rate;}
int thermal_coupled_step(ThermalCoupledRunner *r) {
 if(!r||thermal_coupled_complete(&r->trace)||r->trace.count>=THERMAL_COUPLED_SAMPLES)return 0;
 ThermalSimParticipantState next;ThermalInertReceipt receipt;
 ThermalCoupledSample s={0};const ThermalCoupledSample *last=&r->trace.samples[r->trace.count-1];
 if(!thermal_inert_stage(&r->plan,&r->solid,&r->gas,&r->work,r->face,.25,r->trace.config.window,last->q_j,&next,&receipt))return 0;
 double temperatures[CORE_THERMAL_ROD_MAX_CELLS],rise;
 if(thermal_sim_participant_observe(&r->plan,&next,temperatures)||!physics_sim_heated_face_sample(&r->work,&r->face,.25,&rise))return 0;
 s.tick=receipt.end_tick;s.temperature_k[0]=300+rise;s.temperature_k[1]=temperatures[0];s.temperature_k[2]=temperatures[1];s.q_j=last->q_j+receipt.q_j;
 s.gas_change_j=cfd_passive3d_total(r->work.energy,r->work.grid.count)-r->gas.initial_j;
 s.solid_change_j=next.native.energy_j[0]+next.native.energy_j[1]-(r->trace.config.scenario==1?80:20);
 s.power_w=receipt.q_j*r->trace.config.rate/r->trace.config.window;
 s.mapping_residual_j=receipt.mapping_residual_j;s.time_residual_j=receipt.time_residual_j;s.joint_residual_j=receipt.joint_residual_j;
 const double values[]={s.temperature_k[0],s.temperature_k[1],s.temperature_k[2],s.q_j,s.gas_change_j,s.solid_change_j,s.power_w,s.mapping_residual_j,s.time_residual_j,s.joint_residual_j};const double *v=values;for(unsigned i=0;i<10;i++)if(!isfinite(v[i]))return 0;
 /* No fallible operation after joint adoption. */
 CfdOpenAtmosphere3d swap=r->gas;r->gas=r->work;r->work=swap;r->solid=next;r->trace.samples[r->trace.count++]=s;return 1;
}
