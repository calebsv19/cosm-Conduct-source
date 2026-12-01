#include "assembly.h"
#include "core_thermal_physical.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int assembly_cycle_valid(const AssemblyScenario *s){
 if(s->cycle!=1||!s->assembly_id[0]||!s->phases||s->phases>ASM_PHASES||(strcmp(s->axis,"along_member")&&strcmp(s->axis,"through_thickness")&&strcmp(s->axis,"unassigned")))return 0;
 unsigned begin=0;for(unsigned i=0;i<s->phases;i++){if(s->phase[i].end_step<=begin||s->phase[i].end_step>s->steps)return 0;begin=s->phase[i].end_step;for(unsigned l=0;l<s->layers;l++)if(s->layer[l].power_w!=0||!isfinite(s->phase[i].power_w[l])||fabs(s->phase[i].power_w[l])>1e9)return 0;}return begin==s->steps;
}
void assembly_cycle_power(const AssemblyScenario *s,unsigned step,double *out){
 unsigned phase=0,cell=0;while(phase+1<s->phases&&step>=s->phase[phase].end_step)phase++;
 for(unsigned l=0;l<s->layers;l++){double total=s->cycle?s->phase[phase].power_w[l]:s->layer[l].power_w,allocated=0;for(unsigned n=0;n<s->layer[l].cells;n++){out[cell]=n+1==s->layer[l].cells?ct_remaining_power(total,allocated):ct_share_power(total,s->layer[l].cells);allocated+=out[cell++];}}
}
void assembly_cycle_integral(const AssemblyScenario *s,unsigned steps,double *source,double *sink){
 memset(source,0,ASM_CELLS*sizeof(double));memset(sink,0,ASM_CELLS*sizeof(double));double dt=(double)s->step_num/s->step_den;unsigned begin=0;
 for(unsigned ph=0;ph<(s->cycle?s->phases:1);ph++){unsigned end=s->cycle?s->phase[ph].end_step:s->steps,n=steps>begin?(steps<end?steps:end)-begin:0;double power[ASM_CELLS];assembly_cycle_power(s,begin,power);unsigned cells=0;for(unsigned l=0;l<s->layers;l++)cells+=s->layer[l].cells;for(unsigned i=0;i<cells;i++){source[i]+=ct_cycle_energy(power[i],dt,n);sink[i]+=ct_cycle_energy(-power[i],dt,n);}begin=end;}
}
static int valid_state(const AssemblySession *s,const ThermalSimParticipantState *v){
 if(v->completed_steps>s->trace.scenario.steps||v->time.timebase.domain!=s->plan.timebase.domain||v->time.timebase.ticks_per_second!=s->plan.timebase.ticks_per_second||v->time.ticks!=v->completed_steps*s->plan.step_ticks||v->native.count!=s->plan.model.count||v->last_input_hash)return 0;
 double source[ASM_CELLS],sink[ASM_CELLS],a=0,b=0;assembly_cycle_integral(&s->trace.scenario,(unsigned)v->completed_steps,source,sink);CoreThermalRodState initial;if(core_thermal_material_rod_init(&s->plan.model,s->plan.initial_k,&initial))return 0;
 for(unsigned i=0;i<=s->plan.model.count;i++)if(!isfinite(v->faces_j[i]))return 0;
 double scale=1;for(unsigned i=0;i<s->plan.model.count;i++){if(!isfinite(v->native.energy_j[i])||v->cell_exchange_j[i])return 0;double local=1+fabs(initial.energy_j[i])+fabs(v->native.energy_j[i])+source[i]+sink[i]+fabs(v->faces_j[i])+fabs(v->faces_j[i+1]);double residual=v->native.energy_j[i]-initial.energy_j[i]-source[i]+sink[i]-v->faces_j[i]+v->faces_j[i+1];if(fabs(residual)>8192*DBL_EPSILON*local*fmax(1,(double)v->completed_steps))return 0;scale+=local;a+=source[i];b+=sink[i];}
 return isfinite(v->source_j)&&isfinite(v->sink_j)&&fabs(v->source_j-a)<=8192*DBL_EPSILON*scale*fmax(1,(double)v->completed_steps)&&fabs(v->sink_j-b)<=8192*DBL_EPSILON*scale*fmax(1,(double)v->completed_steps);
}
int assembly_cycle_stage(AssemblySession *s,const ThermalSimParticipantState *old,ThermalSimParticipantState *out){
 if(!valid_state(s,old))return 0;CoreSimTimeInterval interval;if(thermal_sim_participant_interval(&s->plan,old->completed_steps,&interval))return 0;double power[ASM_CELLS];assembly_cycle_power(&s->trace.scenario,(unsigned)old->completed_steps,power);CoreThermalMaterialRodStep step;int status=core_thermal_material_rod_step(&s->plan.model,&old->native,power,s->plan.step_seconds.numerator/(double)s->plan.step_seconds.denominator,&step);
 if(status){snprintf(s->diagnostic,sizeof s->diagnostic,"Native core status %d at step %llu; cycle unchanged. Check bounds/dt/conditioning.",status,(unsigned long long)old->completed_steps);return 0;}
 ThermalSimParticipantState next=*old;next.native=step.result.state;next.time=interval.end;next.completed_steps++;next.source_j+=step.result.source_j;next.sink_j+=step.result.sink_j;for(unsigned f=0;f<=next.native.count;f++)next.faces_j[f]+=step.result.face_transfer_j[f];if(!valid_state(s,&next))return 0;*out=next;return 1;
}
