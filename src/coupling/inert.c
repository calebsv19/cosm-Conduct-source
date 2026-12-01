#include "inert.h"
#include "app/cfd_passive3d.h"
#include <float.h>
#include <math.h>
#include <string.h>

void thermal_inert_copy_gas(CfdOpenAtmosphere3d *d,const CfdOpenAtmosphere3d *s) {
    int n=s->grid.count;
    memcpy(d->velocity,s->velocity,(size_t)s->velocity_count*sizeof(double));
    memcpy(d->pressure,s->pressure,(size_t)n*sizeof(double));
    memcpy(d->energy,s->energy,(size_t)n*sizeof(double));
    memcpy(d->smoke,s->smoke,(size_t)n*sizeof(double));
    memcpy(d->flux,s->flux,(size_t)4*s->boundary_faces*sizeof(double));
    d->steps=s->steps;d->time=s->time;d->initial_j=s->initial_j;d->initial_kg=s->initial_kg;
    d->input_j=s->input_j;d->input_kg=s->input_kg;d->scalar_work_cells=s->scalar_work_cells;
    d->divergence=s->divergence;d->residual=s->residual;
}
int thermal_inert_rebin(const ThermalSimParticipantPlan *p,uint64_t first,uint64_t n,double q,double *out) {
    if(!p||!out||!n||n>100||!isfinite(q)||first% n||first>p->total_steps||n>p->total_steps-first)return 0;
    CoreSimTimeInterval begin,end;if(thermal_sim_participant_interval(p,first,&begin)||thermal_sim_participant_interval(p,first+n-1,&end))return 0;
    CoreSimTimeInterval horizon={{p->timebase,0},{p->timebase,p->total_steps*p->step_ticks}};
    CoreSimDuration step={p->timebase,p->step_ticks},window={p->timebase,p->step_ticks*n};
    CoreSimParticipantSchedule parts[2]={{1,step},{2,window}};CoreSimSchedule schedule;
    if(core_sim_schedule_init(p->timebase.domain,horizon,window,parts,2,&schedule))return 0;
    CoreSimChannelDesc c={0};c.semantic_version=1;c.plan_id=p->timebase.domain;c.channel_id=1;c.producer_id=2;c.consumer_id=1;
    c.quantity_id=c.unit_id=c.spatial_support_id=c.adapter_id=c.profile_id=1;
    c.kind=CORE_SIM_TEMPORAL_INTEGRATED;c.policy=CORE_SIM_POLICY_UNIFORM_RATE;c.max_age.timebase=p->timebase;
    CoreSimExchangeRecord r={0};r.semantic_version=1;r.plan_id=p->timebase.domain;r.channel_id=1;r.window_index=first/n;
    r.sequence=1;r.checkpoint_ref=first+1;r.payload_ref=1;r.kind=CORE_SIM_TEMPORAL_INTEGRATED;
    r.support.interval=(CoreSimTimeInterval){begin.begin,end.end};r.checkpoint_time=end.end;
    double values[100],sum=0;
    for(uint64_t i=0;i<n;i++) {
        CoreSimTimeInterval target;CoreSimExchangeOverlap weights;
        if(thermal_sim_participant_interval(p,first+i,&target)||core_sim_exchange_overlap(&schedule,&c,&r,end.end,target,&weights))return 0;
        if(weights.duration.ticks!=p->step_ticks||weights.source_fraction.numerator!=1||weights.source_fraction.denominator!=n)return 0;
        values[i]=i+1==n?q-sum:q*(double)weights.source_fraction.numerator/(double)weights.source_fraction.denominator;
        sum+=values[i];if(!isfinite(values[i])||!isfinite(sum))return 0;
    }
    memcpy(out,values,(size_t)n*sizeof(double));return 1;
}
static double sum(const double *v,int n) {return cfd_passive3d_total(v,n);}
int thermal_inert_stage(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,
    const CfdOpenAtmosphere3d *gas,CfdOpenAtmosphere3d *work,PhysicsSimHeatedFace face,double depth,
    uint64_t n,double prior_q,ThermalSimParticipantState *out,ThermalInertReceipt *receipt) {
    if(!p||!s||!gas||!work||!out||!receipt||gas==work||gas->storage==work->storage||out==s||
       !cfd_open_atmosphere3d_valid(gas)||!cfd_open_atmosphere3d_valid(work)||thermal_sim_participant_validate(p,s)||!isfinite(prior_q)||
       gas->grid.count!=work->grid.count||gas->solid_box!=work->solid_box||
       memcmp(gas->solid_lo,work->solid_lo,sizeof gas->solid_lo)||memcmp(gas->solid_hi,work->solid_hi,sizeof gas->solid_hi)||
       memcmp(&gas->grid,&work->grid,sizeof gas->grid)||gas->ground!=work->ground||gas->buoyancy!=work->buoyancy||
       gas->conductivity!=work->conductivity||gas->diffusivity!=work->diffusivity||gas->lateral_open!=work->lateral_open||
       gas->mu!=work->mu||gas->gravity!=work->gravity||gas->beta!=work->beta||gas->max_contrast!=work->max_contrast||
       gas->muscl!=work->muscl||gas->scalar_mc!=work->scalar_mc||gas->scalar_rk2!=work->scalar_rk2||
       memcmp(gas->pressure_boundary,work->pressure_boundary,sizeof gas->pressure_boundary)||
       memcmp(gas->ambient_k,work->ambient_k,sizeof gas->ambient_k)||memcmp(gas->ambient_smoke,work->ambient_smoke,sizeof gas->ambient_smoke)||
       gas->rho!=work->rho||gas->cp!=work->cp||gas->reference_k!=work->reference_k||gas->dt!=work->dt||
       !n||n>100||s->completed_steps%n||n>p->total_steps-s->completed_steps||
       gas->steps!=(int)s->completed_steps||p->model.end[0].kind!=CORE_THERMAL_INSULATED||p->model.end[1].kind!=CORE_THERMAL_INSULATED)return 0;
    if(face.axis!=2||face.side!=-1||depth!=.25||p->model.area_m2!=.0625||p->model.count!=2||
       gas->buoyancy||!gas->ground||gas->lateral_open||gas->rho!=1||gas->cp!=64||gas->reference_k!=300||
       (gas->grid.n[0]!=8&&gas->grid.n[0]!=16)||gas->grid.n[1]!=gas->grid.n[0]||gas->grid.n[2]!=gas->grid.n[0])return 0;
    for(int a=0;a<3;a++)if(gas->grid.length[a]!=1||gas->solid_lo[a]!=3*gas->grid.n[a]/8||gas->solid_hi[a]!=5*gas->grid.n[a]/8)return 0;
    double dt=(double)p->step_seconds.numerator/(double)p->step_seconds.denominator;
    const CoreThermalMaterial *m=&p->model.material[0];
    if(gas->dt!=dt||m->cv_min_j_per_m3_k!=m->cv_max_j_per_m3_k||m->min_k!=gas->reference_k||
       face.capacity_j_k!=p->model.area_m2*p->model.width_m[0]*m->cv_min_j_per_m3_k)return 0;
    for(unsigned i=0;i<p->model.count;i++)if(p->power_w[i])return 0;
    double temperature[CORE_THERMAL_ROD_MAX_CELLS];if(thermal_sim_participant_observe(p,s,temperature))return 0;
    face.temperature_k=temperature[0];face.temperature_correction_k=0;face.gas_to_surface_j=0;
    thermal_inert_copy_gas(work,gas);
    if(!physics_sim_heated_face_exchange_depth(work,&face,n*dt,depth))return 0;
    double before=sum(gas->energy,gas->grid.count),after=sum(work->energy,work->grid.count);
    double q=face.gas_to_surface_j,scale=fmax(1,fabs(before)+fabs(after)+fabs(q));
    double map=before-after-q,tol=8192*DBL_EPSILON*scale;
    if(!isfinite(map)||fabs(map)>tol)return 0;
    double amounts[100];if(!thermal_inert_rebin(p,s->completed_steps,n,q,amounts))return 0;
    ThermalSimParticipantState candidate=*s;double allocated=0;
    /* Candidate availability frontier is owned by this co-located transaction;
     * neither participant is published until all native stages and budgets pass. */
    for(uint64_t i=0;i<n;i++) {
        CoreSimTimeInterval interval;ThermalSimParticipantExchange input;ThermalSimParticipantState next;
        double energy[CORE_THERMAL_ROD_MAX_CELLS]={0};energy[0]=amounts[i];
        if(thermal_sim_participant_interval(p,candidate.completed_steps,&interval)||
           thermal_sim_participant_exchange_make(p,interval,s->completed_steps+1,energy,&input)||
           thermal_sim_participant_stage(p,&candidate,interval,&input,interval.end,&next))return 0;
        candidate=next;allocated+=amounts[i];
    }
    double *zero=cfd_memory_calloc((size_t)work->grid.count,sizeof(double));if(!zero)return 0;
    int ok=1;for(uint64_t i=0;i<n&&ok;i++)ok=cfd_open_atmosphere3d_step(work,zero,zero);
    cfd_memory_free(zero);if(!ok)return 0;
    double gas_balance=sum(work->energy,work->grid.count)+prior_q+q-work->initial_j-work->input_j
        -sum(work->flux,work->boundary_faces)+sum(work->flux+work->boundary_faces,work->boundary_faces);
    double solid_change=0;for(unsigned i=0;i<p->model.count;i++)solid_change+=candidate.native.energy_j[i]-s->native.energy_j[i];
    double joint=gas_balance+solid_change-q;
    if(!isfinite(joint)||fabs(joint)>tol*(candidate.completed_steps+1)||fabs(allocated-q)>tol)return 0;
    ThermalInertReceipt result={q,map,allocated-q,joint,candidate.time.ticks};*out=candidate;*receipt=result;return 1;
}
