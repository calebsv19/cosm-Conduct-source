#include "assembly.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static int object(const cJSON *j,const char *const *names,unsigned count){
 if(!cJSON_IsObject(j))return 0;unsigned n=0;
 for(const cJSON *p=j->child;p;p=p->next){unsigned hits=0;for(unsigned i=0;i<count;i++)hits+=p->string&&!strcmp(p->string,names[i]);if(hits!=1)return 0;for(const cJSON *q=j->child;q!=p;q=q->next)if(!strcmp(q->string,p->string))return 0;n++;}return n==count;
}
static int number(const cJSON *j,const char *key,double low,double high,double *out){const cJSON *p=cJSON_GetObjectItemCaseSensitive(j,key);if(!cJSON_IsNumber(p)||!isfinite(p->valuedouble)||p->valuedouble<low||p->valuedouble>high)return 0;*out=p->valuedouble==0?0:p->valuedouble;return 1;}
static int integer(const cJSON *j,const char *key,unsigned low,unsigned high,unsigned *out){double d;if(!number(j,key,low,high,&d)||floor(d)!=d)return 0;*out=(unsigned)d;return 1;}
static int string(const cJSON *j,const char *key,char *out,size_t size){const cJSON *p=cJSON_GetObjectItemCaseSensitive(j,key);if(!cJSON_IsString(p)||!p->valuestring||!p->valuestring[0]||strlen(p->valuestring)>=size)return 0;for(const unsigned char *s=(const unsigned char *)p->valuestring;*s;s++)if(*s<32||*s==127)return 0;strcpy(out,p->valuestring);return 1;}
int assembly_parse(const cJSON *j,AssemblyScenario *out){
 const char *keys[]={"schema","name","area_m2","step_num","step_den","steps","layers","ends","assembly_id","axis","power_schedule"};
 AssemblyScenario s={0};unsigned num,den;char schema[48];
 if(!string(j,"schema",schema,sizeof schema))return 0;s.cycle=!strcmp(schema,"thermal-assembly-v2");
 if((!s.cycle&&strcmp(schema,"thermal-assembly-v1"))||!object(j,keys,s.cycle?11:8)||!string(j,"name",s.name,sizeof s.name)||!number(j,"area_m2",1e-8,1e4,&s.area_m2)||!integer(j,"step_num",1,1000000,&num)||!integer(j,"step_den",1,1000000,&den)||!integer(j,"steps",1,ASM_STEPS,&s.steps))return 0;
 CoreSimTimeRatio ratio;if(core_sim_time_ratio_make(num,den,&ratio))return 0;s.step_num=ratio.numerator;s.step_den=ratio.denominator;
 const cJSON *layers=cJSON_GetObjectItemCaseSensitive(j,"layers"),*ends=cJSON_GetObjectItemCaseSensitive(j,"ends");
 if(!cJSON_IsArray(layers)||!cJSON_IsArray(ends)||cJSON_GetArraySize(ends)!=2||cJSON_GetArraySize(layers)<1||cJSON_GetArraySize(layers)>ASM_LAYERS)return 0;
 s.layers=(unsigned)cJSON_GetArraySize(layers);unsigned cells=0;
 const char *lk[]={"id","source","cells","thickness_m","min_k","max_k","cv_min","cv_max","k_min","k_max","initial_k","power_w","contact_left"};
 for(unsigned i=0;i<s.layers;i++){
  const cJSON *p=cJSON_GetArrayItem(layers,(int)i);AssemblyLayer *l=&s.layer[i];
  if(!object(p,lk,13)||!string(p,"id",l->id,sizeof l->id)||!string(p,"source",l->source,sizeof l->source)||!integer(p,"cells",1,16,&l->cells)||!number(p,"thickness_m",1e-6,100,&l->thickness_m)||!number(p,"min_k",0,1e6,&l->min_k)||!number(p,"max_k",0,1e6,&l->max_k)||!number(p,"cv_min",1e-6,1e12,&l->cv_min)||!number(p,"cv_max",1e-6,1e12,&l->cv_max)||!number(p,"k_min",1e-9,1e6,&l->k_min)||!number(p,"k_max",1e-9,1e6,&l->k_max)||!number(p,"initial_k",l->min_k,l->max_k,&l->initial_k)||!number(p,"power_w",-1e9,1e9,&l->power_w)||!number(p,"contact_left",0,1e10,&l->contact_left)||l->max_k-l->min_k<1e-6||(i==0&&l->contact_left!=0))return 0;
  for(unsigned k=0;k<i;k++)if(!strcmp(l->id,s.layer[k].id))return 0;cells+=l->cells;
 }
 if(cells>ASM_CELLS)return 0;
 const char *ek[]={"kind","temperature_k","h_w_m2_k","contact_m2_k_w"};
 for(unsigned i=0;i<2;i++){const cJSON *p=cJSON_GetArrayItem(ends,(int)i);AssemblyEnd *e=&s.end[i];if(!object(p,ek,4)||!integer(p,"kind",0,2,&e->kind)||!number(p,"temperature_k",0,1e6,&e->temperature_k)||!number(p,"h_w_m2_k",0,1e9,&e->h_w_m2_k)||!number(p,"contact_m2_k_w",0,1e10,&e->contact_m2_k_w)||(e->kind==2&&e->h_w_m2_k<1e-9))return 0;}
 if(s.cycle){
  if(!string(j,"assembly_id",s.assembly_id,sizeof s.assembly_id)||!string(j,"axis",s.axis,sizeof s.axis))return 0;
  const cJSON *ph=cJSON_GetObjectItemCaseSensitive(j,"power_schedule");if(!cJSON_IsArray(ph)||cJSON_GetArraySize(ph)<1||cJSON_GetArraySize(ph)>ASM_PHASES)return 0;s.phases=(unsigned)cJSON_GetArraySize(ph);
  const char *pk[]={"end_step","power_w"};for(unsigned i=0;i<s.phases;i++){const cJSON *item=cJSON_GetArrayItem(ph,(int)i),*watts=cJSON_GetObjectItemCaseSensitive(item,"power_w");if(!object(item,pk,2)||!integer(item,"end_step",1,s.steps,&s.phase[i].end_step)||!cJSON_IsArray(watts)||cJSON_GetArraySize(watts)!=(int)s.layers)return 0;for(unsigned l=0;l<s.layers;l++){const cJSON *v=cJSON_GetArrayItem(watts,(int)l);if(!cJSON_IsNumber(v)||!isfinite(v->valuedouble)||fabs(v->valuedouble)>1e9)return 0;s.phase[i].power_w[l]=v->valuedouble==0?0:v->valuedouble;}}
  if(!assembly_cycle_valid(&s))return 0;
 }
 ThermalSimParticipantPlan plan;if(!assembly_compile(&s,1,&plan))return 0;*out=s;return 1;
}
cJSON *assembly_json(const AssemblyScenario *s){
 cJSON *j=cJSON_CreateObject();cJSON_AddStringToObject(j,"schema",s->cycle?"thermal-assembly-v2":"thermal-assembly-v1");cJSON_AddStringToObject(j,"name",s->name);cJSON_AddNumberToObject(j,"area_m2",s->area_m2);cJSON_AddNumberToObject(j,"step_num",(double)s->step_num);cJSON_AddNumberToObject(j,"step_den",(double)s->step_den);cJSON_AddNumberToObject(j,"steps",s->steps);
 if(s->cycle){cJSON_AddStringToObject(j,"assembly_id",s->assembly_id);cJSON_AddStringToObject(j,"axis",s->axis);cJSON *ph=cJSON_AddArrayToObject(j,"power_schedule");for(unsigned i=0;i<s->phases;i++){cJSON *item=cJSON_CreateObject();cJSON_AddNumberToObject(item,"end_step",s->phase[i].end_step);cJSON *watts=cJSON_AddArrayToObject(item,"power_w");for(unsigned l=0;l<s->layers;l++)cJSON_AddItemToArray(watts,cJSON_CreateNumber(s->phase[i].power_w[l]));cJSON_AddItemToArray(ph,item);}}
 cJSON *layers=cJSON_AddArrayToObject(j,"layers");
 for(unsigned i=0;i<s->layers;i++){const AssemblyLayer *l=&s->layer[i];cJSON *p=cJSON_CreateObject();cJSON_AddStringToObject(p,"id",l->id);cJSON_AddStringToObject(p,"source",l->source);cJSON_AddNumberToObject(p,"cells",l->cells);
 #define ADD(field) cJSON_AddNumberToObject(p,#field,l->field)
 ADD(thickness_m);ADD(min_k);ADD(max_k);ADD(cv_min);ADD(cv_max);ADD(k_min);ADD(k_max);ADD(initial_k);ADD(power_w);ADD(contact_left);
 #undef ADD
 cJSON_AddItemToArray(layers,p);}
 cJSON *ends=cJSON_AddArrayToObject(j,"ends");for(int i=0;i<2;i++){cJSON *p=cJSON_CreateObject();cJSON_AddNumberToObject(p,"kind",s->end[i].kind);cJSON_AddNumberToObject(p,"temperature_k",s->end[i].temperature_k);cJSON_AddNumberToObject(p,"h_w_m2_k",s->end[i].h_w_m2_k);cJSON_AddNumberToObject(p,"contact_m2_k_w",s->end[i].contact_m2_k_w);cJSON_AddItemToArray(ends,p);}return j;
}
int assembly_compile(const AssemblyScenario *s,uint64_t domain,ThermalSimParticipantPlan *out){
 if(!s||!out||!domain||!s->layers||s->layers>ASM_LAYERS||!s->step_num||!s->step_den||s->step_num>1000000||s->step_den>1000000||!s->steps||s->steps>ASM_STEPS)return 0;
 if(s->cycle&&!assembly_cycle_valid(s))return 0;
 ThermalSimParticipantPlan p={0};p.version=p.profile=1;p.timebase=(CoreSimTimebase){domain,s->step_den};p.step_seconds=(CoreSimTimeRatio){s->step_num,s->step_den};p.step_ticks=s->step_num;p.total_steps=s->steps;p.model.area_m2=s->area_m2;
 for(unsigned i=0;i<s->layers;i++){
  const AssemblyLayer *l=&s->layer[i];if(!l->cells||l->cells>16||p.model.count+l->cells>ASM_CELLS)return 0;
  unsigned begin=p.model.count;double allocated=0;
  for(unsigned n=0;n<l->cells;n++){unsigned cell=p.model.count++;p.model.width_m[cell]=l->thickness_m/l->cells;p.model.material[cell]=(CoreThermalMaterial){l->min_k,l->max_k,l->cv_min,l->cv_max,l->k_min,l->k_max};p.initial_k[cell]=l->initial_k;p.power_w[cell]=n+1==l->cells?l->power_w-allocated:l->power_w/l->cells;allocated+=p.power_w[cell];}
  if(i)p.model.contact[begin].resistance_m2_k_per_w=l->contact_left;
 }
 for(int i=0;i<2;i++){
  const AssemblyEnd *e=&s->end[i];if(e->kind>2||!isfinite(e->h_w_m2_k)||(e->kind==2&&e->h_w_m2_k<=0))return 0;
  p.model.end[i]=(CoreThermalEnd){e->kind?CORE_THERMAL_RESERVOIR:CORE_THERMAL_INSULATED,e->temperature_k};p.model.contact[i?p.model.count:0].resistance_m2_k_per_w=e->contact_m2_k_w+(e->kind==2?1/e->h_w_m2_k:0);
 }
 ThermalSimParticipantState state;if(thermal_sim_participant_init(&p,&state))return 0;*out=p;return 1;
}
void assembly_example(unsigned index,AssemblyScenario *s){
 if(index>=3){assembly_example(index==4?0:2,s);s->cycle=1;s->phases=3;strcpy(s->assembly_id,index==5?"heated-member-1":"thermal-stack-1");strcpy(s->axis,index==4?"through_thickness":"along_member");snprintf(s->name,sizeof s->name,"%s",index==4?"Illustrative two-layer contact cycle":index==5?"Illustrative member temperature export":"Illustrative ambient heating hold cooling");s->step_num=10;s->steps=600;for(unsigned l=0;l<s->layers;l++){s->layer[l].power_w=0;s->layer[l].initial_k=293.15;}if(index==4){s->area_m2=.1;s->end[0].temperature_k=s->end[1].temperature_k=293.15;}for(unsigned i=0;i<3;i++){s->phase[i].end_step=(i+1)*200;s->phase[i].power_w[0]=i==0?10:i==1?3:0;}return;}
 memset(s,0,sizeof(*s));s->area_m2=.1;s->step_num=10;s->step_den=1;s->steps=600;s->layers=index==0?2:1;
 snprintf(s->name,sizeof s->name,"%s",index==0?"Illustrative layered wall":index==1?"Illustrative insulated heater":"Illustrative heater to ambient");
 for(unsigned i=0;i<s->layers;i++){AssemblyLayer *l=&s->layer[i];snprintf(l->id,sizeof l->id,"layer-%u",i+1);strcpy(l->source,"Illustrative inputs; not measured or calibrated");l->cells=4;l->thickness_m=.01;l->min_k=250;l->max_k=450;l->cv_min=l->cv_max=1e6;l->k_min=l->k_max=2;l->initial_k=300;}
 if(index==0){s->area_m2=1;s->layer[0].thickness_m=.02;s->layer[0].k_min=s->layer[0].k_max=.12;s->layer[1].k_min=s->layer[1].k_max=.2;s->layer[1].cv_min=s->layer[1].cv_max=2e6;s->layer[1].contact_left=.1;for(int i=0;i<2;i++){s->layer[i].initial_k=290;s->end[i]=(AssemblyEnd){2,i?280:300,10,0};}}
 else if(index==1)s->layer[0].power_w=5;
 else {s->layer[0].power_w=5;s->layer[0].initial_k=293.15;s->layer[0].cv_min=s->layer[0].cv_max=2e6;s->end[0]=(AssemblyEnd){2,293.15,5,0};s->end[1]=(AssemblyEnd){2,293.15,10,0};}
}
