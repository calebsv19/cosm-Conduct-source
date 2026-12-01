#include "session.h"
#include "experiment/durable.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
static uint64_t new_domain(void) {uint64_t domain=0;while(!domain)arc4random_buf(&domain,sizeof domain);return domain;}
const char *thermal_workbench_name(int p) {static const char *names[]={"Insulated heater","Reservoir rod","Contact wall"};return p>=0&&p<3?names[p]:"Opened material experiment";}
static void history(ThermalWorkbench *s) {
    double t[CORE_THERMAL_ROD_MAX_CELLS];if(thermal_sim_participant_observe(&s->plan,&s->state,t))return;
    if(s->history_count==THERMAL_HISTORY){for(unsigned i=1;i<=500;i++){s->history_t[i]=s->history_t[2*i];s->history_first[i]=s->history_first[2*i];s->history_last[i]=s->history_last[2*i];}s->history_count=501;}
    unsigned i=s->history_count++;s->history_t[i]=(float)((double)s->state.time.ticks/s->plan.timebase.ticks_per_second);
    s->history_first[i]=(float)t[0];s->history_last[i]=(float)t[s->plan.model.count-1];
}
int thermal_workbench_apply(ThermalWorkbench *s) {
    if(s->preset<0||s->preset>2)return 1;
    double v[5];for(int i=0;i<5;i++){char *end;v[i]=strtod(s->draft[i],&end);if(!*s->draft[i]||*end||!isfinite(v[i]))goto invalid;}
    if(v[0]<250||v[0]>450||fabs(v[1])>100||v[2]<250||v[2]>450||v[3]<250||v[3]>450||v[4]<0||v[4]>100)goto invalid;
    ThermalSimParticipantPlan p={0};p.version=p.profile=1;p.timebase=(CoreSimTimebase){new_domain(),1};p.step_seconds=(CoreSimTimeRatio){1,1};p.step_ticks=1;p.total_steps=600;
    p.model.area_m2=1;p.model.count=s->preset==0?1:s->preset==1?8:2;
    for(unsigned i=0;i<p.model.count;i++){
        p.model.width_m[i]=1./p.model.count;p.initial_k[i]=v[0];p.power_w[i]=v[1]/p.model.count;
        p.model.material[i]=(CoreThermalMaterial){250,450,100,100,s->preset==2&&i==1?.25:1,s->preset==2&&i==1?.25:1};
    }
    if(s->preset){p.model.end[0]=(CoreThermalEnd){CORE_THERMAL_RESERVOIR,v[2]};p.model.end[1]=(CoreThermalEnd){CORE_THERMAL_RESERVOIR,v[3]};}
    if(s->preset==2)p.model.contact[1].resistance_m2_k_per_w=v[4];
    ThermalSimParticipantState state;if(thermal_sim_participant_init(&p,&state))goto invalid;
    s->plan=p;s->state=state;s->running=0;s->history_count=0;history(s);snprintf(s->message,sizeof s->message,"New experiment accepted. Render observes copied state.");return 0;
invalid:
    snprintf(s->message,sizeof s->message,"Invalid draft: K 250..450, |power| <= 100 W, contact 0..100. Accepted state retained.");return 1;
}
int thermal_workbench_preset(ThermalWorkbench *s,int preset) {
    if(preset<0||preset>2)return 1;
    ThermalWorkbench candidate={0};candidate.preset=preset;
    const char *v[5]={preset==0?"300":"350",preset==0?"10":"0","400","300",preset==2?"1":"0"};
    for(int i=0;i<5;i++)snprintf(candidate.draft[i],32,"%s",v[i]);
    if(thermal_workbench_apply(&candidate))return 1;*s=candidate;return 0;
}
int thermal_workbench_step(ThermalWorkbench *s) {
    if(s->state.completed_steps>=s->plan.total_steps){s->running=0;return 0;}
    CoreSimTimeInterval interval;ThermalSimParticipantState candidate;
    if(thermal_sim_participant_interval(&s->plan,s->state.completed_steps,&interval)||thermal_sim_participant_stage(&s->plan,&s->state,interval,NULL,interval.end,&candidate)){
        s->running=0;snprintf(s->message,sizeof s->message,"Step refused: accepted state retained (material range/solve). Reset or choose a new draft.");return 1;
    }
    s->state=candidate;history(s);if(s->state.completed_steps==s->plan.total_steps)s->running=0;return 0;
}
int thermal_workbench_reset(ThermalWorkbench *s) {
    ThermalSimParticipantPlan plan=s->plan;plan.timebase.domain=new_domain();
    ThermalSimParticipantState initial;if(thermal_sim_participant_init(&plan,&initial))return 1;s->plan=plan;
    s->state=initial;s->running=0;s->history_count=0;history(s);snprintf(s->message,sizeof s->message,"Reset to the accepted model's initial state.");return 0;
}
int thermal_workbench_model_text(const ThermalSimParticipantPlan *p,char *text,size_t size) {
    FILE *f=tmpfile();if(!f)return 1;
    fprintf(f,"thermal-material-rod-v1 %u %.17g %.17g %llu ",p->model.count,p->model.area_m2,(double)p->step_seconds.numerator/p->step_seconds.denominator,(unsigned long long)p->total_steps);
    for(int e=0;e<2;e++){if(p->model.end[e].kind==CORE_THERMAL_INSULATED)fprintf(f,"insulated %.17g ",p->model.end[e].temperature_k);else fprintf(f,"temperature %.17g ",p->model.end[e].temperature_k);}fputs("\n",f);
    for(unsigned i=0;i<p->model.count;i++){const CoreThermalMaterial *m=&p->model.material[i];fprintf(f,"%.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n",p->model.width_m[i],m->min_k,m->max_k,m->cv_min_j_per_m3_k,m->cv_max_j_per_m3_k,m->conductivity_min_w_per_m_k,m->conductivity_max_w_per_m_k,p->initial_k[i],p->power_w[i],p->model.contact[i].resistance_m2_k_per_w);}
    fprintf(f,"right_contact %.17g\n",p->model.contact[p->model.count].resistance_m2_k_per_w);
    long n=ftell(f);if(n<0||(size_t)n>=size||fflush(f)||fseek(f,0,SEEK_SET)){fclose(f);return 1;}
    size_t got=fread(text,1,(size_t)n,f);int bad=ferror(f)||got!=(size_t)n;fclose(f);text[got]=0;return bad;
}
int thermal_workbench_save(const ThermalWorkbench *s,const char *run) {
    char text[131072];if(thermal_workbench_model_text(&s->plan,text,sizeof text))return 1;
    return thermal_sim_durable_export(text,strlen(text),&s->plan,&s->state,run);
}
int thermal_workbench_open(ThermalWorkbench *s,const char *run) {
    ThermalSimParticipantPlan p;ThermalSimParticipantState state;
    if(thermal_sim_durable_snapshot(run,&p,&state))return 1;
    s->plan=p;s->state=state;s->preset=-1;s->running=0;s->history_count=0;history(s);
    snprintf(s->message,sizeof s->message,"Opened accepted checkpoint. History starts here; choose a preset to author another model.");return 0;
}
double thermal_workbench_balance(const ThermalWorkbench *s) {
    CoreThermalRodState initial;double change=0,incoming=0;if(core_thermal_material_rod_init(&s->plan.model,s->plan.initial_k,&initial))return NAN;
    for(unsigned i=0;i<s->plan.model.count;i++){change+=s->state.native.energy_j[i]-initial.energy_j[i];incoming+=s->state.cell_exchange_j[i];}
    return change-s->state.source_j+s->state.sink_j-incoming-s->state.faces_j[0]+s->state.faces_j[s->plan.model.count];
}
