#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *global_keys[]={"name","area_m2","step_num","step_den","steps","assembly_id","axis"};
static const char *layer_keys[]={"id","source","thickness_m","cells","min_k","max_k","cv_min","cv_max","k_min","k_max","initial_k","power_w","contact_left"};
static const char *end_keys[]={"kind","temperature_k","h_w_m2_k","contact_m2_k_w"};
static cJSON *target(cJSON *root,const AssemblyEditor *e,unsigned i,const char **key){
 if(e->section==0){*key=global_keys[i];return root;}
 if(e->section==1){*key=layer_keys[i];return cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root,"layers"),(int)e->layer);}
 *key=end_keys[i%4];return cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(root,"ends"),(int)(i/4));
}
static void fill(ThermalUi *u){AssemblyEditor *e=&u->editor;e->fields=e->section==0?(e->draft.cycle?7:5):e->section==1?13:e->section==2?8:e->section==4?e->draft.layers+1:0;e->field=-1;if(e->phase>=e->draft.phases)e->phase=0;
 if(e->section==4){snprintf(e->values[0],sizeof e->values[0],"%u",e->draft.phase[e->phase].end_step);for(unsigned l=0;l<e->draft.layers;l++)snprintf(e->values[l+1],sizeof e->values[l+1],"%.17g",e->draft.phase[e->phase].power_w[l]);return;}cJSON *j=assembly_json(&e->draft);
 for(unsigned i=0;i<e->fields;i++){const char *key;cJSON *p=target(j,e,i,&key),*v=cJSON_GetObjectItemCaseSensitive(p,key);if(cJSON_IsString(v))snprintf(e->values[i],sizeof e->values[i],"%s",v->valuestring);else snprintf(e->values[i],sizeof e->values[i],"%.17g",v->valuedouble);}cJSON_Delete(j);
}
static int store(ThermalUi *u){AssemblyEditor *e=&u->editor;if(e->section==3)return 1;
 if(e->section==4){AssemblyScenario candidate=e->draft;for(unsigned i=0;i<e->fields;i++){char *end;double d=strtod(e->values[i],&end);if(!e->values[i][0]||*end||!isfinite(d)||(i==0&&(d<1||d>candidate.steps||floor(d)!=d)))goto bad_cycle;if(i==0)candidate.phase[e->phase].end_step=(unsigned)d;else candidate.phase[e->phase].power_w[i-1]=d;}if(assembly_cycle_valid(&candidate)){e->draft=candidate;return 1;}
 bad_cycle:snprintf(e->message,sizeof e->message,"Invalid cycle: ordered end steps, full coverage and bounded total watts required.");return 0;}
 cJSON *j=assembly_json(&e->draft);int ok=1;
 for(unsigned i=0;i<e->fields;i++){const char *key;cJSON *p=target(j,e,i,&key),*old=cJSON_GetObjectItemCaseSensitive(p,key),*v;
  if(cJSON_IsString(old))v=cJSON_CreateString(e->values[i]);else{char *end;double d=strtod(e->values[i],&end);if(!e->values[i][0]||*end||!isfinite(d)){ok=0;break;}v=cJSON_CreateNumber(d);}
  cJSON_ReplaceItemInObjectCaseSensitive(p,key,v);
 }
 if(ok&&e->section==0&&e->draft.cycle){const cJSON *steps=cJSON_GetObjectItemCaseSensitive(j,"steps");if(cJSON_IsNumber(steps)&&steps->valuedouble>=1&&steps->valuedouble<=ASM_STEPS&&floor(steps->valuedouble)==steps->valuedouble&&(unsigned)steps->valuedouble!=e->draft.steps){cJSON *ph=cJSON_GetObjectItemCaseSensitive(j,"power_schedule");for(unsigned n=0;n<e->draft.phases;n++)cJSON_ReplaceItemInObjectCaseSensitive(cJSON_GetArrayItem(ph,(int)n),"end_step",cJSON_CreateNumber((double)((uint64_t)e->draft.phase[n].end_step*(unsigned)steps->valuedouble/e->draft.steps)));}}
 AssemblyScenario candidate;if(ok)ok=assembly_parse(j,&candidate);if(ok)e->draft=candidate;else snprintf(e->message,sizeof e->message,"Invalid draft. Fix units/ranges, unique IDs and first-layer contact=0; accepted state retained.");cJSON_Delete(j);return ok;
}
static int dispatch(ThermalUi *u,const char *op,cJSON *args){cJSON *request=assembly_request(&u->assembly,op,args),*reply=assembly_dispatch(&u->assembly,request);int ok=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(reply,"ok"));snprintf(u->editor.message,sizeof u->editor.message,"%s: %s",op,ok?"accepted":"refused; accepted state retained");if(!ok&&u->assembly.diagnostic[0])snprintf(u->editor.message,sizeof u->editor.message,"%s: %.200s",op,u->assembly.diagnostic);const cJSON *published=cJSON_GetObjectItemCaseSensitive(reply,"published_path");
 if(cJSON_IsString(published))snprintf(u->editor.message,sizeof u->editor.message,"Published; confirmation incomplete. Inspect %.155s",published->valuestring);
 cJSON_Delete(reply);cJSON_Delete(request);return ok;}
void assembly_editor_load(ThermalUi *u){u->editor.draft=u->assembly.trace.scenario;if(u->editor.layer>=u->editor.draft.layers)u->editor.layer=0;u->editor.sample=u->assembly.trace.count-1;u->assembly.human_draft=0;fill(u);}
void assembly_editor_layout(ThermalUi *u){
 AssemblyEditor *e=&u->editor;int width=(u->width-350)/2;
 for(unsigned i=0;i<e->fields;i++)e->rects[i]=(SDL_Rect){310+(int)(i%2)*width,270+(int)(i/2)*50,width-14,26};
 u->count=37;for(unsigned i=12;i<17;i++)u->controls[i].enabled=0;
 u->controls[3].enabled=0;u->controls[4].enabled=u->controls[6].enabled=!u->assembly.replay&&!assembly_complete(&u->assembly.trace);u->controls[7].enabled=!u->assembly.replay;
 for(unsigned i=18;i<37;i++)u->controls[i]=(KitUiInteractionControl){i+1,{0,0,0,0},1};
 u->controls[18].bounds=(KitRenderRect){20,300,260,34};
 u->controls[19].bounds=(KitRenderRect){20,348,120,34};u->controls[20].bounds=(KitRenderRect){160,348,120,34};
 u->controls[21].bounds=(KitRenderRect){20,392,120,34};u->controls[22].bounds=(KitRenderRect){160,392,120,34};
 u->controls[23].bounds=(KitRenderRect){20,436,260,34};u->controls[24].bounds=(KitRenderRect){20,480,120,34};u->controls[32].bounds=(KitRenderRect){160,480,120,34};u->controls[25].bounds=(KitRenderRect){20,524,260,34};
 u->controls[30].bounds=(KitRenderRect){20,568,120,34};u->controls[31].bounds=(KitRenderRect){160,568,120,34};
 u->controls[8].bounds=(KitRenderRect){310,132,145,34};u->controls[9].bounds=(KitRenderRect){465,132,145,34};u->controls[10].bounds=(KitRenderRect){620,132,94,34};
 for(unsigned i=26;i<30;i++)u->controls[i].bounds=(KitRenderRect){310+140*(float)(i-26),174,130,34};
 u->controls[21].enabled=e->draft.layers<ASM_LAYERS;u->controls[22].enabled=e->draft.layers>1;u->controls[25].enabled=u->controls[26].enabled=assembly_complete(&u->assembly.trace);
 if(u->assembly.human_draft){u->controls[8].enabled=u->controls[9].enabled=u->controls[18].enabled=0;for(unsigned i=26;i<30;i++)u->controls[i].enabled=0;}
 for(unsigned i=33;i<37;i++){u->controls[i].bounds=(KitRenderRect){-100,-100,1,1};u->controls[i].enabled=0;if(e->section==4){u->controls[i].bounds=(KitRenderRect){310+(float)(i-33)*140,530,130,34};u->controls[i].enabled=1;}}if(e->section==4){u->controls[35].enabled=e->draft.phases<ASM_PHASES;u->controls[36].enabled=e->draft.phases>1;}
 u->controls[30].enabled=e->sample>0;u->controls[31].enabled=e->sample+1<u->assembly.trace.count;
}
int assembly_editor_activate(ThermalUi *u,unsigned id){
 AssemblyEditor *e=&u->editor;
 if(id>=9&&id<=10){dispatch(u,"pause",NULL);thermal_ui_cancel(u);return (int)id;}
 if(id>=27&&id<=30){dispatch(u,"pause",NULL);thermal_ui_cancel(u);return (int)id;}
 if(id==5)dispatch(u,"run",NULL);else if(id==6)dispatch(u,"pause",NULL);
 else if(id==7){dispatch(u,"pause",NULL);cJSON *a=cJSON_CreateObject();cJSON_AddNumberToObject(a,"steps",1);dispatch(u,"step",a);e->sample=u->assembly.trace.count-1;}
 else if(id==8){dispatch(u,"pause",NULL);if(dispatch(u,"reset",NULL))assembly_editor_load(u);}
 else if(id==19){dispatch(u,"pause",NULL);assembly_example(++e->example%6,&e->draft);if(e->layer>=e->draft.layers)e->layer=0;u->assembly.human_draft=1;fill(u);}
 else if(id==20||id==21||id==24){thermal_ui_cancel(u);if(!store(u))return 0;if(id==24){e->section=(e->section+1)%5;if(e->section==4&&!e->draft.cycle){e->draft.cycle=1;e->draft.phases=1;strcpy(e->draft.assembly_id,"assembly-1");strcpy(e->draft.axis,"unassigned");e->draft.phase[0].end_step=e->draft.steps;for(unsigned l=0;l<e->draft.layers;l++){e->draft.phase[0].power_w[l]=e->draft.layer[l].power_w;e->draft.layer[l].power_w=0;}u->assembly.human_draft=1;}}else e->layer=(e->layer+e->draft.layers+(id==20?-1:1))%e->draft.layers;fill(u);}
 else if(id==22||id==23){thermal_ui_cancel(u);if(!store(u))return 0;
  if(id==22&&e->draft.layers<ASM_LAYERS){unsigned n=e->draft.layers;e->draft.layer[n]=e->draft.layer[e->layer];unsigned suffix=n+1;int unique;do{snprintf(e->draft.layer[n].id,sizeof e->draft.layer[n].id,"layer-%u",suffix++);unique=1;for(unsigned k=0;k<n;k++)if(!strcmp(e->draft.layer[k].id,e->draft.layer[n].id))unique=0;}while(!unique);e->draft.layer[n].contact_left=0;for(unsigned ph=0;ph<e->draft.phases;ph++)e->draft.phase[ph].power_w[n]=0;e->layer=e->draft.layers++;}
  if(id==23&&e->draft.layers>1){for(unsigned n=e->layer+1;n<e->draft.layers;n++)e->draft.layer[n-1]=e->draft.layer[n];for(unsigned ph=0;ph<e->draft.phases;ph++)for(unsigned n=e->layer+1;n<e->draft.layers;n++)e->draft.phase[ph].power_w[n-1]=e->draft.phase[ph].power_w[n];e->draft.layers--;if(e->layer>=e->draft.layers)e->layer=e->draft.layers-1;e->draft.layer[0].contact_left=0;}
  u->assembly.human_draft=1;fill(u);
 }
 else if(id==25){thermal_ui_cancel(u);if(store(u)){dispatch(u,"pause",NULL);cJSON *a=cJSON_CreateObject();cJSON_AddItemToObject(a,"scenario",assembly_json(&e->draft));if(dispatch(u,"replace",a))assembly_editor_load(u);}}
 else if(id==26)dispatch(u,"keep_reference",NULL);
 else if(id==31||id==32){dispatch(u,"pause",NULL);if(id==31&&e->sample)e->sample--;if(id==32&&e->sample+1<u->assembly.trace.count)e->sample++;e->section=3;fill(u);}
 else if(id>=34&&id<=37){thermal_ui_cancel(u);if(!store(u))return 0;if(id==34)e->phase=(e->phase+e->draft.phases-1)%e->draft.phases;else if(id==35)e->phase=(e->phase+1)%e->draft.phases;
  else if(id==36&&e->draft.phases<ASM_PHASES){unsigned begin=e->phase?e->draft.phase[e->phase-1].end_step:0,end=e->draft.phase[e->phase].end_step;if(end-begin<2){snprintf(e->message,sizeof e->message,"Cannot split a one-step phase.");return 0;}for(unsigned n=e->draft.phases;n>e->phase;n--)e->draft.phase[n]=e->draft.phase[n-1];e->draft.phase[e->phase].end_step=begin+(end-begin)/2;e->draft.phases++;u->assembly.human_draft=1;}
  else if(id==37&&e->draft.phases>1){if(e->phase==e->draft.phases-1){e->draft.phase[e->phase-1].end_step=e->draft.steps;e->draft.phases--;e->phase--;}else{e->draft.phase[e->phase].end_step=e->draft.phase[e->phase+1].end_step;for(unsigned n=e->phase+2;n<e->draft.phases;n++)e->draft.phase[n-1]=e->draft.phase[n];e->draft.phases--;}u->assembly.human_draft=1;}fill(u);
 }
 else if(id==33){thermal_ui_cancel(u);assembly_editor_load(u);snprintf(e->message,sizeof e->message,"Unapplied draft discarded; accepted scenario retained.");}
 return 0;
}
int assembly_editor_event(ThermalUi *u,const SDL_Event *event){
 AssemblyEditor *e=&u->editor;
 if(u->field>=0){KitUiTextEventResult result=kit_ui_text_event_sdl(&u->edit,event);if(result.changed)u->assembly.human_draft=1;if(result.submit){thermal_ui_cancel(u);assembly_editor_activate(u,25);return 1;}if(result.cancel){thermal_ui_cancel(u);return 1;}if(result.consumed)return 1;}
 if(event->type==SDL_MOUSEBUTTONDOWN&&event->button.button==SDL_BUTTON_LEFT){SDL_Point point={event->button.x,event->button.y};for(unsigned i=0;i<e->fields;i++)if(e->section!=3&&SDL_PointInRect(&point,&e->rects[i])){dispatch(u,"pause",NULL);thermal_ui_cancel(u);u->field=(int)i;kit_ui_text_bind(&u->edit,e->values[i],sizeof e->values[i],KIT_UI_TEXT_SINGLE_LINE);kit_ui_text_command(&u->edit,KIT_UI_TEXT_SELECT_ALL,0);SDL_StartTextInput();SDL_SetTextInputRect(&e->rects[i]);return 1;}
  if(point.x>=u->workspace.x&&point.x<u->workspace.x+u->workspace.w&&point.y>=250&&point.y<=300){double x=u->workspace.x,total=0;const AssemblyScenario *s=&u->assembly.trace.scenario;for(unsigned i=0;i<s->layers;i++)total+=s->layer[i].thickness_m;unsigned cell=0;for(unsigned l=0;l<s->layers;l++)for(unsigned n=0;n<s->layer[l].cells;n++){double width=u->workspace.w*s->layer[l].thickness_m/s->layer[l].cells/total;if(point.x>=x&&point.x<x+width)e->cell=cell;x+=width;cell++;}}
 }
 return 0;
}
int assembly_editor_file(ThermalUi *u,unsigned intent,const char *path){const char *op=intent==9?"checkpoint_save":intent==10?"checkpoint_open":intent==27?"result_export":intent==28?"result_replay":intent==29?"scenario_save":"scenario_open";cJSON *a=cJSON_CreateObject();cJSON_AddStringToObject(a,"path",path);int ok=dispatch(u,op,a);if(ok&&(intent==10||intent==28||intent==30))assembly_editor_load(u);return ok;}
