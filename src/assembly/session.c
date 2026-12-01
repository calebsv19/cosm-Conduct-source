#include "assembly.h"
#include "thermal_sim_engine.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint64_t domain(void){uint64_t n=0;while(!n)arc4random_buf(&n,sizeof n);return n;}
static void sample(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *state,AssemblySample *out){
 memset(out,0,sizeof(*out));double t[CORE_THERMAL_ROD_MAX_CELLS];for(unsigned i=0;i<p->model.count;i++){double volume=p->model.area_m2*p->model.width_m[i];CoreThermalProperties hi;core_thermal_material_evaluate(&p->model.material[i],p->model.material[i].max_k,&hi);core_thermal_material_invert(&p->model.material[i],fmin(state->native.energy_j[i]/volume,hi.enthalpy_j_per_m3),&t[i]);}
 for(unsigned i=0;i<p->model.count;i++){out->temperature_k[i]=t[i];out->energy_j[i]=state->native.energy_j[i];}
 for(unsigned i=0;i<=p->model.count;i++)out->faces_j[i]=state->faces_j[i];out->source_j=state->source_j;out->sink_j=state->sink_j;
}
int assembly_replace(AssemblySession *s,const AssemblyScenario *scenario){
 AssemblyScenario copy=*scenario;ThermalSimParticipantPlan plan;ThermalSimParticipantState state;if(!assembly_compile(&copy,domain(),&plan)||thermal_sim_participant_init(&plan,&state))return 0;
 s->plan=plan;s->state=state;memset(&s->trace,0,sizeof s->trace);s->trace.scenario=copy;strcpy(s->trace.engine,THERMAL_SIM_ENGINE_ID);s->trace.count=1;sample(&plan,&state,&s->trace.sample[0]);s->running=s->replay=0;s->diagnostic[0]=0;return 1;
}
void assembly_init(AssemblySession *s){memset(s,0,sizeof(*s));snprintf(s->instance,sizeof s->instance,"%016llx",(unsigned long long)domain());AssemblyScenario example;assembly_example(0,&example);assembly_replace(s,&example);s->revision=1;}
int assembly_advance(AssemblySession *s,unsigned steps){
 if(s->replay||!steps||steps>64||s->state.completed_steps+steps>s->plan.total_steps||s->trace.count+steps>ASM_STEPS+1)return 0;
 AssemblySample *pending=calloc(steps,sizeof(*pending));if(!pending){snprintf(s->diagnostic,sizeof s->diagnostic,"Observation allocation refused");return 0;}ThermalSimParticipantState accepted=s->state;
 for(unsigned i=0;i<steps;i++){CoreSimTimeInterval interval;ThermalSimParticipantState candidate;int status=thermal_sim_participant_interval(&s->plan,accepted.completed_steps,&interval);if(!status&&s->trace.scenario.cycle){if(!assembly_cycle_stage(s,&accepted,&candidate)){free(pending);return 0;}}else if(!status)status=thermal_sim_participant_stage(&s->plan,&accepted,interval,NULL,interval.end,&candidate);if(status){snprintf(s->diagnostic,sizeof s->diagnostic,"Native participant refused status %d; check material range, timestep and conditioning. Accepted state retained.",status);free(pending);return 0;}accepted=candidate;sample(&s->plan,&accepted,&pending[i]);}
 memcpy(&s->trace.sample[s->trace.count],pending,steps*sizeof(*pending));s->trace.count+=steps;s->state=accepted;s->diagnostic[0]=0;free(pending);if(s->state.completed_steps==s->plan.total_steps)s->running=0;return 1;
}
int assembly_complete(const AssemblyTrace *t){return t&&t->scenario.steps<=ASM_STEPS&&t->count==t->scenario.steps+1;}
int assembly_comparable(const AssemblyTrace *a,const AssemblyTrace *b){
 if(a->scenario.cycle!=b->scenario.cycle||(a->scenario.cycle&&(strcmp(a->scenario.assembly_id,b->scenario.assembly_id)||strcmp(a->scenario.axis,b->scenario.axis))))return 0;
 if(!assembly_complete(a)||!assembly_complete(b)||a->scenario.layers!=b->scenario.layers||strcmp(a->engine,b->engine))return 0;
 const AssemblyScenario *x=&a->scenario,*y=&b->scenario;
 if(x->steps*x->step_num*y->step_den!=y->steps*y->step_num*x->step_den)return 0;
 for(unsigned i=0;i<x->layers;i++)if(strcmp(x->layer[i].id,y->layer[i].id))return 0;return 1;
}
double assembly_mean(const AssemblyTrace *t,unsigned index,unsigned layer){if(!t||index>=t->count||layer>=t->scenario.layers)return NAN;unsigned begin=0;for(unsigned i=0;i<layer;i++)begin+=t->scenario.layer[i].cells;double total=0;for(unsigned i=0;i<t->scenario.layer[layer].cells;i++)total+=t->sample[index].temperature_k[begin+i];return total/t->scenario.layer[layer].cells;}
cJSON *assembly_comparison(const AssemblyTrace *a,const AssemblyTrace *b){
 if(!assembly_comparable(a,b))return NULL;double delta[ASM_LAYERS]={0};unsigned i=0,j=0,common=0;
 while(i<a->count&&j<b->count){uint64_t ta=(uint64_t)i*a->scenario.step_num*b->scenario.step_den,tb=(uint64_t)j*b->scenario.step_num*a->scenario.step_den;if(ta<tb)i++;else if(tb<ta)j++;else{for(unsigned k=0;k<a->scenario.layers;k++)delta[k]=fmax(delta[k],fabs(assembly_mean(a,i,k)-assembly_mean(b,j,k)));i++;j++;common++;}}
 cJSON *result=cJSON_CreateObject();cJSON_AddNumberToObject(result,"common_times",common);cJSON *values=cJSON_AddArrayToObject(result,"layer_max_delta_k");for(unsigned k=0;k<a->scenario.layers;k++)cJSON_AddItemToArray(values,cJSON_CreateNumber(delta[k]));cJSON_AddStringToObject(result,"meaning","Scenario difference at exact common times; not automatically a convergence verdict");return result;
}
cJSON *assembly_inspect(const AssemblySession *s,unsigned index){
 if(index>=s->trace.count)return NULL;const AssemblySample *p=&s->trace.sample[index];cJSON *j=cJSON_CreateObject();cJSON_AddStringToObject(j,"instance",s->instance);cJSON_AddNumberToObject(j,"revision",(double)s->revision);cJSON_AddStringToObject(j,"engine",s->trace.engine);unsigned phase=0;while(phase+1<s->trace.scenario.phases&&s->trace.count-1>=s->trace.scenario.phase[phase].end_step)phase++;cJSON_AddNumberToObject(j,"cycle_phase",phase);cJSON_AddStringToObject(j,"last_native_diagnostic",s->diagnostic);cJSON_AddBoolToObject(j,"human_draft_pending",s->human_draft);cJSON_AddBoolToObject(j,"running",s->running);cJSON_AddBoolToObject(j,"replay",s->replay);cJSON_AddNumberToObject(j,"sample",index);cJSON_AddNumberToObject(j,"completed_steps",s->trace.count-1);cJSON_AddNumberToObject(j,"time_num",(double)(index*s->trace.scenario.step_num));cJSON_AddNumberToObject(j,"time_den",(double)s->trace.scenario.step_den);cJSON_AddItemToObject(j,"scenario",assembly_json(&s->trace.scenario));
 cJSON *temps=cJSON_AddArrayToObject(j,"temperature_k"),*energies=cJSON_AddArrayToObject(j,"energy_j"),*layers=cJSON_AddArrayToObject(j,"cell_layer"),*faces=cJSON_AddArrayToObject(j,"face_transfer_j");unsigned count=0;double change=0;
 for(unsigned l=0;l<s->trace.scenario.layers;l++)for(unsigned n=0;n<s->trace.scenario.layer[l].cells;n++){cJSON_AddItemToArray(temps,cJSON_CreateNumber(p->temperature_k[count]));cJSON_AddItemToArray(energies,cJSON_CreateNumber(p->energy_j[count]));cJSON_AddItemToArray(layers,cJSON_CreateString(s->trace.scenario.layer[l].id));change+=p->energy_j[count]-s->trace.sample[0].energy_j[count];count++;}
 for(unsigned n=0;n<=count;n++)cJSON_AddItemToArray(faces,cJSON_CreateNumber(p->faces_j[n]));
 cJSON_AddNumberToObject(j,"source_j",p->source_j);cJSON_AddNumberToObject(j,"sink_j",p->sink_j);cJSON_AddNumberToObject(j,"stored_change_j",change);cJSON_AddNumberToObject(j,"boundary_into_j",p->faces_j[0]-p->faces_j[count]);cJSON_AddNumberToObject(j,"balance_residual_j",change-p->source_j+p->sink_j-p->faces_j[0]+p->faces_j[count]);
 cJSON *compare=assembly_comparison(&s->trace,&s->reference);if(compare)cJSON_AddItemToObject(j,"comparison",compare);return j;
}
