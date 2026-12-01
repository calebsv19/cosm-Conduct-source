#include "receiver.h"
#include "core_thermal_physical.h"
#include "inert.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static int digest(const char *s){return s[64]==0&&strspn(s,"0123456789abcdef")==64;}
static void bytes(uint64_t *h,const void *p,size_t n){const unsigned char *v=p;while(n--){*h^=*v++;*h*=UINT64_C(1099511628211);}}
static void number(uint64_t *h,double v){char b[64];int n=snprintf(b,sizeof b,"%a;",v);bytes(h,b,(size_t)n);}
static void integer(uint64_t *h,uint64_t v){char b[32];int n=snprintf(b,sizeof b,"%llu;",(unsigned long long)v);bytes(h,b,(size_t)n);}
static int bounded(double v,double lo,double hi){return isfinite(v)&&v>=lo&&v<=hi;}
static uint64_t binding(const ThermalReceiverConfig *c){
 uint64_t h=UINT64_C(14695981039346656037);bytes(&h,c->fixture_sha256,65);bytes(&h,c->producer_sha256,65);bytes(&h,c->support_sha256,65);
 integer(&h,c->version);integer(&h,c->cells);integer(&h,c->quantity);integer(&h,c->unit);integer(&h,c->sign);
 for(int i=0;i<3;i++){number(&h,c->face_lo_m[i]);number(&h,c->face_hi_m[i]);}number(&h,c->area_m2);number(&h,c->reference_k);number(&h,c->max_k);
 for(unsigned i=0;i<c->cells;i++){number(&h,c->width_m[i]);number(&h,c->cv_j_m3_k[i]);number(&h,c->conductivity_w_m_k[i]);number(&h,c->initial_k[i]);}
 integer(&h,c->timebase.domain);integer(&h,c->timebase.ticks_per_second);integer(&h,c->total_steps);integer(&h,c->window_steps);return h?h:1;
}
static uint64_t payload(const ThermalReceiverExchange *x){
 uint64_t h=UINT64_C(14695981039346656037);bytes(&h,x->fixture_sha256,65);bytes(&h,x->producer_sha256,65);bytes(&h,x->support_sha256,65);
 integer(&h,x->binding);integer(&h,x->sequence);integer(&h,x->source_checkpoint_ref);integer(&h,x->quantity);integer(&h,x->unit);integer(&h,x->sign);
 integer(&h,x->interval.begin.timebase.domain);integer(&h,x->interval.begin.timebase.ticks_per_second);integer(&h,x->interval.begin.ticks);
 integer(&h,x->interval.end.timebase.domain);integer(&h,x->interval.end.timebase.ticks_per_second);integer(&h,x->interval.end.ticks);number(&h,x->q_j);return h?h:1;
}
static int plan(const ThermalReceiverConfig *c,ThermalSimParticipantPlan *p){
 if(!c||c->version!=1||c->cells<1||c->cells>2||c->quantity!=1||c->unit!=1||c->sign!=1||
    !digest(c->fixture_sha256)||!digest(c->producer_sha256)||!digest(c->support_sha256)||
    !c->timebase.domain||c->timebase.ticks_per_second<1||c->timebase.ticks_per_second>1000000||
    !c->total_steps||c->total_steps>100000||!c->window_steps||c->window_steps>100||c->total_steps%c->window_steps||
    !bounded(c->area_m2,1e-12,1e6)||!bounded(c->reference_k,0,1e6)||!bounded(c->max_k,c->reference_k+1e-6,1e6))return 0;
 for(int a=0;a<3;a++)if(!bounded(c->face_lo_m[a],-1e6,1e6)||!bounded(c->face_hi_m[a],-1e6,1e6))return 0;
 if(c->face_hi_m[2]!=c->face_lo_m[2]||c->face_hi_m[0]<=c->face_lo_m[0]||c->face_hi_m[1]<=c->face_lo_m[1]||
    c->area_m2!=(c->face_hi_m[0]-c->face_lo_m[0])*(c->face_hi_m[1]-c->face_lo_m[1]))return 0;
 memset(p,0,sizeof(*p));p->version=p->profile=1;p->timebase=c->timebase;p->step_ticks=1;
 p->step_seconds=(CoreSimTimeRatio){1,c->timebase.ticks_per_second};p->total_steps=c->total_steps;p->model.count=c->cells;p->model.area_m2=c->area_m2;
 for(unsigned i=0;i<c->cells;i++){
  if(!bounded(c->width_m[i],1e-9,1e3)||!bounded(c->cv_j_m3_k[i],1e-6,1e12)||!bounded(c->conductivity_w_m_k[i],1e-9,1e6)||!bounded(c->initial_k[i],c->reference_k,c->max_k))return 0;
  p->model.width_m[i]=c->width_m[i];p->initial_k[i]=c->initial_k[i];
  p->model.material[i]=(CoreThermalMaterial){c->reference_k,c->max_k,c->cv_j_m3_k[i],c->cv_j_m3_k[i],c->conductivity_w_m_k[i],c->conductivity_w_m_k[i]};
 }return 1;
}
static int valid(const ThermalReceiver *r){
 ThermalSimParticipantPlan p;if(!r||!plan(&r->config,&p)||r->binding!=binding(&r->config)||memcmp(&p,&r->plan,sizeof p)||thermal_sim_participant_validate(&p,&r->solid)||
  r->solid.completed_steps%r->config.window_steps||r->windows!=r->solid.completed_steps/r->config.window_steps||!isfinite(r->received_q_j))return 0;
 double sum=0;for(unsigned i=0;i<p.model.count;i++)sum+=r->solid.cell_exchange_j[i];
 return fabs(sum-r->received_q_j)<=8192*DBL_EPSILON*(1+fabs(sum)+fabs(r->received_q_j))*fmax(1,(double)r->solid.completed_steps);
}
int thermal_receiver_init(const ThermalReceiverConfig *c,ThermalReceiver *out){
 if(!out)return 0;ThermalReceiver r={0};if(!plan(c,&r.plan))return 0;r.config=*c;r.binding=binding(c);
 if(thermal_sim_participant_init(&r.plan,&r.solid))return 0;*out=r;return 1;
}
int thermal_receiver_observe(const ThermalReceiver *r,ThermalReceiverObservation *out){
 if(!out||!valid(r))return 0;ThermalReceiverObservation v={0};v.time=r->solid.time;v.cells=r->config.cells;v.received_q_j=r->received_q_j;
 double t[CORE_THERMAL_ROD_MAX_CELLS];if(thermal_sim_participant_observe(&r->plan,&r->solid,t))return 0;
 for(unsigned i=0;i<v.cells;i++){
  v.capacity_j_k[i]=ct_receiver_capacity(r->config.area_m2,r->config.width_m[i],r->config.cv_j_m3_k[i]);v.enthalpy_j[i]=r->solid.native.energy_j[i];v.temperature_k[i]=t[i];
  v.temperature_rise_k[i]=ct_increment(v.enthalpy_j[i],v.capacity_j_k[i]);
  v.solid_change_j+=ct_receiver_change(v.enthalpy_j[i],v.capacity_j_k[i],r->config.initial_k[i],r->config.reference_k);
 }v.balance_residual_j=v.solid_change_j-v.received_q_j;
 if(!isfinite(v.balance_residual_j))return 0;*out=v;return 1;
}
static int equal(CoreSimTimePoint a,CoreSimTimePoint b){int order;return core_sim_time_point_compare(a,b,&order)==CORE_SIM_TIME_OK&&order==0;}
int thermal_receiver_exchange_make(const ThermalReceiver *r,CoreSimTimeInterval interval,uint64_t ref,double q,ThermalReceiverExchange *out){
 if(!out||!valid(r)||!ref||!bounded(q,-1e6,1e6))return 0;ThermalReceiverExchange x={0};
 memcpy(x.fixture_sha256,r->config.fixture_sha256,65);memcpy(x.producer_sha256,r->config.producer_sha256,65);memcpy(x.support_sha256,r->config.support_sha256,65);
 x.binding=r->binding;x.quantity=x.unit=x.sign=1;x.sequence=r->windows+1;x.source_checkpoint_ref=ref;x.interval=interval;x.q_j=q;x.payload_hash=payload(&x);*out=x;return 1;
}
int thermal_receiver_stage(const ThermalReceiver *r,const ThermalReceiverExchange *x,CoreSimTimePoint available,ThermalReceiver *out,ThermalReceiverReceipt *receipt){
 if(!out||out==r||!receipt||!valid(r)||!x||!digest(x->fixture_sha256)||!digest(x->producer_sha256)||!digest(x->support_sha256)||
    strcmp(x->fixture_sha256,r->config.fixture_sha256)||strcmp(x->producer_sha256,r->config.producer_sha256)||strcmp(x->support_sha256,r->config.support_sha256)||
    x->binding!=r->binding||x->quantity!=1||x->unit!=1||x->sign!=1||x->sequence!=r->windows+1||!x->source_checkpoint_ref||
    !bounded(x->q_j,-1e6,1e6)||x->payload_hash!=payload(x)||!equal(x->interval.begin,r->solid.time)||!equal(available,x->interval.end)||
    r->config.window_steps>r->plan.total_steps-r->solid.completed_steps)return 0;
 CoreSimTimeInterval last;if(thermal_sim_participant_interval(&r->plan,r->solid.completed_steps+r->config.window_steps-1,&last)||!equal(last.end,x->interval.end))return 0;
 double amounts[100];if(!thermal_inert_rebin(&r->plan,r->solid.completed_steps,r->config.window_steps,x->q_j,amounts))return 0;
 ThermalReceiver candidate=*r;double allocated=0;
 for(uint64_t i=0;i<r->config.window_steps;i++){
  CoreSimTimeInterval interval;ThermalSimParticipantExchange input;ThermalSimParticipantState next;double energy[CORE_THERMAL_ROD_MAX_CELLS]={0};energy[0]=amounts[i];
  if(thermal_sim_participant_interval(&r->plan,candidate.solid.completed_steps,&interval)||thermal_sim_participant_exchange_make(&r->plan,interval,x->source_checkpoint_ref,energy,&input)||
     thermal_sim_participant_stage(&r->plan,&candidate.solid,interval,&input,interval.end,&next))return 0;
  candidate.solid=next;allocated+=amounts[i];
 }
 candidate.received_q_j+=x->q_j;candidate.windows++;
 ThermalReceiverReceipt result={0};result.interval=x->interval;result.source_checkpoint_ref=x->source_checkpoint_ref;result.payload_hash=x->payload_hash;
 result.q_j=x->q_j;result.allocated_q_j=allocated;result.time_residual_j=allocated-x->q_j;
 if(!thermal_receiver_observe(&candidate,&result.accepted_candidate))return 0;
 double scale=1+fabs(candidate.received_q_j)+fabs(result.accepted_candidate.solid_change_j);
 double tolerance=8192*DBL_EPSILON*scale*fmax(1,(double)candidate.solid.completed_steps);
 if(fabs(result.time_residual_j)>tolerance||fabs(result.accepted_candidate.balance_residual_j)>tolerance)return 0;
 *out=candidate;*receipt=result;return 1;
}
