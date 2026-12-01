#include "thermal_sim/participant.h"
#include "core_thermal_physical.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int equal_point(CoreSimTimePoint a,CoreSimTimePoint b) {
    int order;return core_sim_time_point_compare(a,b,&order)==CORE_SIM_TIME_OK&&order==0;
}
static int schedule(const ThermalSimParticipantPlan *p,CoreSimSchedule *s,CoreSimParticipantSchedule *participants) {
    if(!p||p->version!=1||p->profile!=THERMAL_SIM_PROFILE_MATERIAL_ROD||p->required_features||
       !p->total_steps||p->total_steps>100000||!p->step_ticks||p->timebase.ticks_per_second>1000000000)return 0;
    CoreSimDuration step,horizon;CoreSimTimePoint begin,end;CoreSimTimeInterval interval;
    if(core_sim_duration_from_seconds(p->timebase,p->step_seconds,&step)||step.ticks!=p->step_ticks||
       core_sim_duration_scale(step,(CoreSimTimeRatio){p->total_steps,1},&horizon)||
       core_sim_time_point_make(p->timebase,0,&begin)||core_sim_time_point_add(begin,horizon,&end)||
       core_sim_time_interval_make(begin,end,&interval))return 0;
    double dt=(double)p->step_seconds.numerator/(double)p->step_seconds.denominator;
    if(!isfinite(dt)||dt<1e-9||dt>1e9)return 0;
    participants[0]=(CoreSimParticipantSchedule){1,step};participants[1]=(CoreSimParticipantSchedule){2,step};
    return core_sim_schedule_init(p->timebase.domain,interval,step,participants,2,s)==CORE_SIM_SCHEDULE_OK;
}
static ThermalSimParticipantStatus plan_status(const ThermalSimParticipantPlan *p) {
    if(!p)return THERMAL_SIM_PARTICIPANT_INVALID;
    if(p->version!=1||p->profile!=THERMAL_SIM_PROFILE_MATERIAL_ROD||p->required_features)return THERMAL_SIM_PARTICIPANT_UNSUPPORTED;
    CoreSimTimeRatio normalized;
    if(core_sim_time_ratio_make(p->step_seconds.numerator,p->step_seconds.denominator,&normalized)||
       normalized.numerator!=p->step_seconds.numerator||normalized.denominator!=p->step_seconds.denominator)return THERMAL_SIM_PARTICIPANT_INVALID;
    CoreSimSchedule s;CoreSimParticipantSchedule parts[2];CoreThermalRodState initial;
    if(!schedule(p,&s,parts)||core_thermal_material_rod_init(&p->model,p->initial_k,&initial))return THERMAL_SIM_PARTICIPANT_INVALID;
    for(unsigned i=0;i<p->model.count;++i)if(!isfinite(p->power_w[i])||fabs(p->power_w[i])>1e12)return THERMAL_SIM_PARTICIPANT_INVALID;
    return THERMAL_SIM_PARTICIPANT_OK;
}
ThermalSimParticipantStatus thermal_sim_participant_interval(const ThermalSimParticipantPlan *p,uint64_t index,CoreSimTimeInterval *out) {
    ThermalSimParticipantStatus status=plan_status(p);if(status)return status;
    CoreSimSchedule s;CoreSimParticipantSchedule parts[2];
    if(!out||!schedule(p,&s,parts)||core_sim_schedule_step(&s,1,index,out))return THERMAL_SIM_PARTICIPANT_INVALID;
    return THERMAL_SIM_PARTICIPANT_OK;
}
ThermalSimParticipantStatus thermal_sim_participant_init(const ThermalSimParticipantPlan *p,ThermalSimParticipantState *out) {
    ThermalSimParticipantStatus status=plan_status(p);if(status)return status;
    if(!out)return THERMAL_SIM_PARTICIPANT_INVALID;
    ThermalSimParticipantState state={0};
    if(core_thermal_material_rod_init(&p->model,p->initial_k,&state.native)||core_sim_time_point_make(p->timebase,0,&state.time))return THERMAL_SIM_PARTICIPANT_INVALID;
    *out=state;return THERMAL_SIM_PARTICIPANT_OK;
}
static int temperatures(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,double *out) {
    for(unsigned i=0;i<p->model.count;++i) {
        double volume=p->model.area_m2*p->model.width_m[i];CoreThermalProperties hi;
        if(core_thermal_material_evaluate(&p->model.material[i],p->model.material[i].max_k,&hi)||
           !isfinite(s->native.energy_j[i])||s->native.energy_j[i]<0||s->native.energy_j[i]>volume*hi.enthalpy_j_per_m3)return 0;
        double h=fmin(s->native.energy_j[i]/volume,hi.enthalpy_j_per_m3);
        if(core_thermal_material_invert(&p->model.material[i],h,&out[i]))return 0;
    }
    return 1;
}
ThermalSimParticipantStatus thermal_sim_participant_validate(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s) {
    ThermalSimParticipantStatus status=plan_status(p);if(status)return status;
    if(!s||s->native.count!=p->model.count||s->completed_steps>p->total_steps||!isfinite(s->source_j)||s->source_j<0||
       !isfinite(s->sink_j)||s->sink_j<0)return THERMAL_SIM_PARTICIPANT_INVALID;
    CoreSimDuration step,elapsed;CoreSimTimePoint origin,expected;
    if(core_sim_duration_make(p->timebase,p->step_ticks,&step)||core_sim_duration_scale(step,(CoreSimTimeRatio){s->completed_steps,1},&elapsed)||
       core_sim_time_point_make(p->timebase,0,&origin)||core_sim_time_point_add(origin,elapsed,&expected)||!equal_point(expected,s->time))return THERMAL_SIM_PARTICIPANT_INVALID;
    double t[CORE_THERMAL_ROD_MAX_CELLS];if(!temperatures(p,s,t))return THERMAL_SIM_PARTICIPANT_INVALID;
    CoreThermalRodState initial;if(core_thermal_material_rod_init(&p->model,p->initial_k,&initial))return THERMAL_SIM_PARTICIPANT_INVALID;
    double dt=(double)p->step_seconds.numerator/(double)p->step_seconds.denominator,scale=1,change=0,exchange=0,source=0,sink=0;
    for(unsigned i=0;i<=p->model.count;++i)if(!isfinite(s->faces_j[i]))return THERMAL_SIM_PARTICIPANT_INVALID;
    for(unsigned i=0;i<p->model.count;++i) {
        double external=ct_external(p->power_w[i],dt)*(double)s->completed_steps;
        if(!isfinite(s->cell_exchange_j[i]))return THERMAL_SIM_PARTICIPANT_INVALID;
        double local=1+fabs(initial.energy_j[i])+fabs(s->native.energy_j[i])+fabs(external)+fabs(s->cell_exchange_j[i])+fabs(s->faces_j[i])+fabs(s->faces_j[i+1]);
        double residual=s->native.energy_j[i]-initial.energy_j[i]-external-s->cell_exchange_j[i]-s->faces_j[i]+s->faces_j[i+1];
        if(fabs(residual)>8192*DBL_EPSILON*local*fmax(1,(double)s->completed_steps))return THERMAL_SIM_PARTICIPANT_INVALID;
        change+=s->native.energy_j[i]-initial.energy_j[i];exchange+=s->cell_exchange_j[i];scale+=local;
        source+=ct_positive(external);sink+=ct_positive(-external);
    }
    double tolerance=8192*DBL_EPSILON*scale*fmax(1,(double)s->completed_steps);
    if(fabs(s->source_j-source)>tolerance||fabs(s->sink_j-sink)>tolerance||
       fabs(change-s->source_j+s->sink_j-exchange-s->faces_j[0]+s->faces_j[p->model.count])>tolerance)return THERMAL_SIM_PARTICIPANT_INVALID;
    if(!s->completed_steps) {
        if(s->last_input_hash||s->source_j||s->sink_j)return THERMAL_SIM_PARTICIPANT_INVALID;
        for(unsigned i=0;i<p->model.count;++i)if(s->native.energy_j[i]!=initial.energy_j[i]||s->cell_exchange_j[i])return THERMAL_SIM_PARTICIPANT_INVALID;
        for(unsigned i=0;i<=p->model.count;++i)if(s->faces_j[i])return THERMAL_SIM_PARTICIPANT_INVALID;
    }
    return THERMAL_SIM_PARTICIPANT_OK;
}
static uint64_t input_hash(const ThermalSimParticipantExchange *in) {
    uint64_t hash=UINT64_C(14695981039346656037);char text[128];
    int n=snprintf(text,sizeof(text),"%llu %llu %u\n",(unsigned long long)in->record.window_index,
                   (unsigned long long)in->record.checkpoint_ref,in->cells);
    for(int j=0;j<n;++j){hash^=(unsigned char)text[j];hash*=UINT64_C(1099511628211);}
    for(unsigned i=0;i<in->cells;++i) {
        n=snprintf(text,sizeof(text),"%a\n",in->energy_j[i]);
        for(int j=0;j<n;++j){hash^=(unsigned char)text[j];hash*=UINT64_C(1099511628211);}
    }
    return hash?hash:1;
}
static CoreSimChannelDesc channel(const ThermalSimParticipantPlan *p) {
    CoreSimChannelDesc c={0};c.semantic_version=1;c.plan_id=p->timebase.domain;c.channel_id=1;
    c.producer_id=2;c.consumer_id=1;c.quantity_id=c.unit_id=c.spatial_support_id=c.adapter_id=c.profile_id=1;
    c.kind=CORE_SIM_TEMPORAL_INTEGRATED;c.policy=CORE_SIM_POLICY_UNIFORM_RATE;c.max_age.timebase=p->timebase;return c;
}
ThermalSimParticipantStatus thermal_sim_participant_exchange_make(const ThermalSimParticipantPlan *p,CoreSimTimeInterval interval,
    uint64_t producer_ref,const double *energy,ThermalSimParticipantExchange *out) {
    if(plan_status(p)||!energy||!out||!producer_ref)return THERMAL_SIM_PARTICIPANT_INVALID;
    CoreSimTimeInterval expected;uint64_t index=interval.begin.ticks/p->step_ticks;
    if(thermal_sim_participant_interval(p,index,&expected)||!equal_point(interval.begin,expected.begin)||!equal_point(interval.end,expected.end))return THERMAL_SIM_PARTICIPANT_INVALID;
    ThermalSimParticipantExchange in={0};in.channel=channel(p);in.cells=p->model.count;
    in.record.semantic_version=1;in.record.plan_id=p->timebase.domain;in.record.channel_id=1;
    in.record.window_index=index;in.record.sequence=1;in.record.checkpoint_ref=producer_ref;
    in.record.kind=CORE_SIM_TEMPORAL_INTEGRATED;in.record.support.interval=interval;in.record.checkpoint_time=interval.end;
    for(unsigned i=0;i<in.cells;++i){if(!isfinite(energy[i]))return THERMAL_SIM_PARTICIPANT_INVALID;in.energy_j[i]=energy[i];}
    in.record.payload_ref=input_hash(&in);*out=in;return THERMAL_SIM_PARTICIPANT_OK;
}
ThermalSimParticipantStatus thermal_sim_participant_stage(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,
    CoreSimTimeInterval interval,const ThermalSimParticipantExchange *input,CoreSimTimePoint available,ThermalSimParticipantState *out) {
    ThermalSimParticipantStatus status=thermal_sim_participant_validate(p,s);if(status)return status;
    if(!out)return THERMAL_SIM_PARTICIPANT_INVALID;
    uint64_t index=interval.begin.ticks/p->step_ticks;CoreSimTimeInterval expected;
    if(thermal_sim_participant_interval(p,index,&expected)||!equal_point(interval.begin,expected.begin)||!equal_point(interval.end,expected.end))return THERMAL_SIM_PARTICIPANT_INVALID;
    uint64_t hash=0;
    if(input) {
        const CoreSimChannelDesc *c=&input->channel;const CoreSimExchangeRecord *r=&input->record;
        if(c->semantic_version!=1||r->semantic_version!=1||c->required_features||r->required_features||
           c->quantity_id!=1||c->unit_id!=1||c->spatial_support_id!=1||c->adapter_id!=1||c->profile_id!=1||
           c->kind!=CORE_SIM_TEMPORAL_INTEGRATED||c->policy!=CORE_SIM_POLICY_UNIFORM_RATE||r->kind!=CORE_SIM_TEMPORAL_INTEGRATED)
            return THERMAL_SIM_PARTICIPANT_UNSUPPORTED;
        if(input->cells!=p->model.count||c->plan_id!=p->timebase.domain||c->channel_id!=1||c->producer_id!=2||c->consumer_id!=1||
           r->window_index!=index||r->sequence!=1||!equal_point(r->support.interval.begin,interval.begin)||
           !equal_point(r->support.interval.end,interval.end)||!equal_point(r->checkpoint_time,interval.end))return THERMAL_SIM_PARTICIPANT_INVALID;
        for(unsigned i=0;i<input->cells;++i)if(!isfinite(input->energy_j[i]))return THERMAL_SIM_PARTICIPANT_INVALID;
        hash=input_hash(input);if(r->payload_ref!=hash)return THERMAL_SIM_PARTICIPANT_INVALID;
        CoreSimSchedule schedule_value;CoreSimParticipantSchedule parts[2];
        if(!schedule(p,&schedule_value,parts)||core_sim_exchange_record_admit(&schedule_value,c,r,available))return THERMAL_SIM_PARTICIPANT_INVALID;
    }
    if(index+1==s->completed_steps)return hash==s->last_input_hash?THERMAL_SIM_PARTICIPANT_REPLAY:THERMAL_SIM_PARTICIPANT_CONFLICT;
    if(index!=s->completed_steps||!equal_point(interval.begin,s->time))return THERMAL_SIM_PARTICIPANT_CONFLICT;
    double dt=(double)p->step_seconds.numerator/(double)p->step_seconds.denominator,power[CORE_THERMAL_ROD_MAX_CELLS];
    for(unsigned i=0;i<p->model.count;++i){power[i]=ct_exchange_power(p->power_w[i],ct_heat_transfer(input?input->energy_j[i]:0),dt);if(!isfinite(power[i]))return THERMAL_SIM_PARTICIPANT_INVALID;}
    CoreThermalMaterialRodStep native;
    if(core_thermal_material_rod_step(&p->model,&s->native,power,dt,&native))return THERMAL_SIM_PARTICIPANT_SOLVE_FAILED;
    ThermalSimParticipantState candidate=*s;candidate.native=native.result.state;candidate.time=interval.end;
    candidate.completed_steps++;candidate.last_input_hash=hash;
    for(unsigned i=0;i<p->model.count;++i) {
        double external=ct_external(p->power_w[i],dt);
        candidate.source_j+=ct_positive(external);candidate.sink_j+=ct_positive(-external);
        candidate.cell_exchange_j[i]+=input?input->energy_j[i]:0;
    }
    for(unsigned i=0;i<=p->model.count;++i)candidate.faces_j[i]+=native.result.face_transfer_j[i];
    if(thermal_sim_participant_validate(p,&candidate))return THERMAL_SIM_PARTICIPANT_SOLVE_FAILED;
    *out=candidate;return THERMAL_SIM_PARTICIPANT_OK;
}
ThermalSimParticipantStatus thermal_sim_participant_observe(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,double *out) {
    ThermalSimParticipantStatus status=thermal_sim_participant_validate(p,s);if(status)return status;
    if(!out)return THERMAL_SIM_PARTICIPANT_INVALID;
    double values[CORE_THERMAL_ROD_MAX_CELLS];if(!temperatures(p,s,values))return THERMAL_SIM_PARTICIPANT_INVALID;
    memcpy(out,values,p->model.count*sizeof(double));return THERMAL_SIM_PARTICIPANT_OK;
}
