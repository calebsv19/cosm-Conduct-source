#include "ui.h"
#include "kit_viz.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static const cJSON *get(const cJSON *j,const char *key){return cJSON_GetObjectItemCaseSensitive(j,key);}
static void text(ThermalPaint *r,TTF_Font *f,int x,int y,const char *s){(void)f;thermal_paint_text(r,x,y,s,(KitRenderColor){225,231,239,255});}
static int dispatch(ThermalUi *u,const char *op,cJSON *args){cJSON *req=assembly_request(&u->assembly,op,args),*reply=assembly_dispatch(&u->assembly,req);int ok=cJSON_IsTrue(get(reply,"ok"));snprintf(u->heated_message,sizeof u->heated_message,"%s",ok?"Accepted sealed observations. One-way quasi-static response; no feedback.":"Refused; prior accepted view and human draft retained.");cJSON_Delete(req);cJSON_Delete(reply);return ok;}
void thermal_heated_layout(ThermalUi *u){
 u->count=47;u->controls[46]=(KitUiInteractionControl){47,{20,252,260,34},1};for(unsigned i=3;i<46;i++)if(i!=10&&i!=11&&i!=17&&i!=37)u->controls[i]=(KitUiInteractionControl){i+1,{-100,-100,1,1},0};
 u->controls[10]=(KitUiInteractionControl){11,{20,570,260,34},1};
 for(unsigned i=38;i<46;i++)u->controls[i]=(KitUiInteractionControl){i+1,{-100,-100,1,1},1};
 u->controls[38].bounds=(KitRenderRect){u->workspace.x,132,180,34};u->controls[39].bounds=(KitRenderRect){510,132,180,34};u->controls[45].bounds=(KitRenderRect){710,132,260,34};
 for(unsigned i=40;i<44;i++)u->controls[i].bounds=(KitRenderRect){u->workspace.x+120*(float)(i-40),176,110,34};u->controls[44].bounds=(KitRenderRect){800,176,170,34};
 int loaded=u->assembly.heated_document!=NULL;for(unsigned i=39;i<45;i++)u->controls[i].enabled=loaded&&!u->assembly.human_draft;
 u->controls[38].enabled=!u->assembly.human_draft;
 u->controls[45].enabled=!u->assembly.human_draft&&*THERMAL_HEATED_DEMO;
 if(u->study_mode){thermal_study_layout(u);return;}
 if(loaded){const cJSON *doc=u->assembly.heated_document;u->controls[40].enabled&=u->assembly.heated_sample>0;u->controls[41].enabled&=u->assembly.heated_sample+1<(unsigned)cJSON_GetArraySize(get(doc,"samples"));u->controls[42].enabled&=u->assembly.heated_cell>0;u->controls[43].enabled&=u->assembly.heated_cell+1<(unsigned)cJSON_GetArraySize(get(doc,"geometry"));}
}
int thermal_heated_file(ThermalUi *u,const char *path){cJSON *a=cJSON_CreateObject();cJSON_AddStringToObject(a,"path",path);int ok=dispatch(u,"heated_open",a);if(ok){u->heated_mode=1;u->assembly_mode=u->coupled_mode=0;}return ok;}
int thermal_heated_activate(ThermalUi *u,unsigned id){
 if(id==47||u->study_mode)return thermal_study_activate(u,id);
 if(id==39){thermal_ui_cancel(u);return 39;}if(id==46){thermal_heated_file(u,THERMAL_HEATED_DEMO);return 0;}
 const cJSON *doc=u->assembly.heated_document;if(!doc)return 0;cJSON *a=cJSON_CreateObject();
 if(id==40)cJSON_AddStringToObject(a,"case",u->assembly.heated_case?"free":"restrained");
 else if(id==41||id==42){unsigned n=u->assembly.heated_sample;if(id==41&&n)n--;if(id==42&&n+1<(unsigned)cJSON_GetArraySize(get(doc,"samples")))n++;cJSON_AddItemToObject(a,"sample",cJSON_Duplicate(get(cJSON_GetArrayItem(get(doc,"samples"),(int)n),"sample"),1));}
 else if(id==43||id==44){unsigned n=u->assembly.heated_cell;if(id==43&&n)n--;if(id==44&&n+1<(unsigned)cJSON_GetArraySize(get(doc,"geometry")))n++;cJSON_AddStringToObject(a,"cell",get(cJSON_GetArrayItem(get(doc,"geometry"),(int)n),"cell_id")->valuestring);}
 else if(id==45)cJSON_AddBoolToObject(a,"show_provenance",!u->assembly.heated_provenance);else{cJSON_Delete(a);return 0;}
 dispatch(u,"heated_select",a);return 0;
}
void thermal_heated_draw(ThermalUi *u,ThermalPaint *r,TTF_Font *font){
 if(u->study_mode){thermal_study_draw(u,r,font);return;}
 const cJSON *doc=u->assembly.heated_document;char label[256];
 text(r,font,u->workspace.x,76,doc?get(doc,"name")->valuestring:"Durable electrically heated member");
 text(r,font,u->inspector.x,416,"Electrical -> Thermal -> Structural");text(r,font,u->inspector.x,444,"Free / axially restrained cases");text(r,font,u->inspector.x,472,"Exact stored times and cell mapping");text(r,font,u->inspector.x,500,"Magnification is visual only.");text(r,font,u->inspector.x,528,"No mechanical or electrical feedback.");
 if(!doc){text(r,font,u->workspace.x,104,"Open a sealed heated-member experiment.");text(r,font,u->workspace.x,240,"Create editable experiments through the heated-member CLI or MCP run/resume tools.");text(r,font,u->workspace.x,270,"A failed or incomplete candidate cannot replace the accepted view.");return;}
 const cJSON *rows=get(doc,"samples"),*geometry=get(doc,"geometry"),*row=cJSON_GetArrayItem(rows,(int)u->assembly.heated_sample),*cases=get(row,"cases"),*mechanical=get(cases,u->assembly.heated_case?"restrained":"free"),*cell=cJSON_GetArrayItem(geometry,(int)u->assembly.heated_cell);unsigned count=(unsigned)cJSON_GetArraySize(geometry);
 snprintf(label,sizeof label,"%s | sample %.0f | exact time %.0f/%.0f s | stage %s",u->assembly.heated_case?"AXIALLY RESTRAINED":"FREE END",get(row,"sample")->valuedouble,get(row,"time_num")->valuedouble,get(row,"time_den")->valuedouble,get(doc,"phase")->valuestring);text(r,font,u->workspace.x,104,label);
 snprintf(label,sizeof label,"Cell %s -> Structural %s",get(cell,"cell_id")->valuestring,get(cell,"member")->valuestring);text(r,font,u->workspace.x,216,label);
 if(u->assembly.heated_provenance){const cJSON *p=get(doc,"provenance");const char *keys[]={"electrical_sha256","electrical_plan","allocation_sha256","thermal_result_sha256","thermal_engine","structural_binary_sha256","structural_host_sha256","request_sha256","authored_scenario_sha256"};
  snprintf(label,sizeof label,"Provenance page %u/3 / original identifiers",u->provenance_page+1);text(r,font,u->workspace.x,182,label);
  for(unsigned n=0;n<3;n++){unsigned i=u->provenance_page*3+n;int y=248+(int)n*86;text(r,font,u->workspace.x,y,keys[i]);const cJSON *v=get(p,keys[i]);const char *value=cJSON_IsString(v)?v->valuestring:"not present in this accepted stage";snprintf(label,sizeof label,"%.32s",value);text(r,font,u->workspace.x,y+22,label);if(strlen(value)>32)text(r,font,u->workspace.x,y+44,value+32);}
  const cJSON *sources=get(doc,"authored_sources");if(sources){SDL_Rect notes={u->workspace.x,u->height-120,u->workspace.w,50};thermal_paint_clip(r,&notes);snprintf(label,sizeof label,"Thermal: %.159s",get(sources,"thermal")->valuestring);text(r,font,u->workspace.x,u->height-120,label);snprintf(label,sizeof label,"Mechanical: %.159s",get(sources,"mechanical")->valuestring);text(r,font,u->workspace.x,u->height-96,label);thermal_paint_clip(r,NULL);}
  text(r,font,u->workspace.x,u->height-65,"Hashes identify frozen artifacts; they do not authenticate physical measurements.");return;
 }
 double low=1e6,high=0;for(const cJSON *s=rows->child;s;s=s->next)for(const cJSON *v=get(s,"temperature_k")->child;v;v=v->next){low=fmin(low,v->valuedouble);high=fmax(high,v->valuedouble);}low=floor(low);high=fmax(low+1,ceil(high));
 const cJSON *comp=get(u->assembly.study,"comparison");int paired=0;if(comp){const cJSON *hash=get(doc,"experiment_sha256"),*a=get(comp,"baseline_sha256"),*b=get(comp,"candidate_sha256");paired=!strcmp(hash->valuestring,a->valuestring)||!strcmp(hash->valuestring,b->valuestring);if(paired){const cJSON *range=get(comp,"temperature_scale_k");low=floor(cJSON_GetArrayItem(range,0)->valuedouble);high=fmax(low+1,ceil(cJSON_GetArrayItem(range,1)->valuedouble));}}
 float temperatures[8];uint8_t rgba[32];for(unsigned i=0;i<count;i++)temperatures[i]=(float)cJSON_GetArrayItem(get(row,"temperature_k"),(int)i)->valuedouble;kit_viz_build_heatmap_rgba(temperatures,count,1,(float)low,(float)high,KIT_VIZ_COLORMAP_HEAT,rgba,sizeof rgba);
 double length=get(cJSON_GetArrayItem(geometry,(int)count-1),"end_m")->valuedouble;double width=u->workspace.w-40;
 for(unsigned i=0;i<count;i++){const cJSON *g=cJSON_GetArrayItem(geometry,(int)i);double begin=get(g,"begin_m")->valuedouble,end=get(g,"end_m")->valuedouble;SDL_Rect rect={u->workspace.x+(int)(width*begin/length),250,(int)ceil(width*(end-begin)/length),48};thermal_paint_color(r,rgba[4*i],rgba[4*i+1],rgba[4*i+2],255);thermal_paint_fill(r,&rect);thermal_paint_color(r,i==u->assembly.heated_cell?255:30,i==u->assembly.heated_cell?255:30,i==u->assembly.heated_cell?255:30,255);thermal_paint_outline(r,&rect);}
 snprintf(label,sizeof label,"Temperature colors %.3g..%.3g K (full history) | span %.6g m",low,high,length);text(r,font,u->workspace.x,310,label);
 thermal_paint_color(r,145,152,165,255);thermal_paint_line(r,u->workspace.x,355,u->workspace.x+(int)width,355);
 double previous=0;thermal_paint_color(r,89,183,247,255);double mag=get(paired?comp:doc,"magnification")->valuedouble;
 if(mechanical){for(unsigned i=0;i<count;i++){double end=get(cJSON_GetArrayItem(geometry,(int)i),"end_m")->valuedouble;const cJSON *v=cJSON_GetArrayItem(get(mechanical,"displacement_m"),(int)i);double dx=cJSON_GetArrayItem(v,0)->valuedouble;double next=width*(end+mag*dx)/length;thermal_paint_line(r,u->workspace.x+(int)previous,380,u->workspace.x+(int)next,380);SDL_Rect node={u->workspace.x-3+(int)next,377,6,6};thermal_paint_fill(r,&node);previous=next;}}
 snprintf(label,sizeof label,"Gray: original | cyan: Structural displacement x %.6g (display only)",mag);text(r,font,u->workspace.x,400,label);
 snprintf(label,sizeof label,"%.7g K | deposited %.7g J | thermal residual %.3g J",temperatures[u->assembly.heated_cell],get(row,"source_j")->valuedouble,get(row,"residual_j")->valuedouble);text(r,font,u->workspace.x,438,label);
 if(mechanical){unsigned c=u->assembly.heated_cell;const cJSON *d=cJSON_GetArrayItem(get(mechanical,"displacement_m"),(int)c);snprintf(label,sizeof label,"Cell end ux %.7g um | axial force %.7g N",1e6*cJSON_GetArrayItem(d,0)->valuedouble,cJSON_GetArrayItem(get(mechanical,"axial_force_n"),(int)c)->valuedouble);text(r,font,u->workspace.x,470,label);
  snprintf(label,sizeof label,"Tension %.7g Pa | compression %.7g Pa",cJSON_GetArrayItem(get(mechanical,"tension_pa"),(int)c)->valuedouble,cJSON_GetArrayItem(get(mechanical,"compression_pa"),(int)c)->valuedouble);text(r,font,u->workspace.x,502,label);
  snprintf(label,sizeof label,"End reactions x: left %.7g N | right %.7g N",cJSON_GetArrayItem(get(mechanical,"left_reaction_n"),0)->valuedouble,cJSON_GetArrayItem(get(mechanical,"right_reaction_n"),0)->valuedouble);text(r,font,u->workspace.x,534,label);
 }else text(r,font,u->workspace.x,470,"Mechanical case pending; no mechanical values are inferred.");
 snprintf(label,sizeof label,"Structural Tref %.7g K | alpha %.7g /K",get(doc,"stress_free_temperature_k")->valuedouble,get(doc,"expansion_per_k")->valuedouble);text(r,font,u->workspace.x,570,label);
 const cJSON *p=get(doc,"provenance");snprintf(label,sizeof label,"Allocated heat %.7g J | unallocated losses %.7g J",get(p,"allocated_energy_j")->valuedouble,get(p,"unallocated_energy_j")->valuedouble);text(r,font,u->workspace.x,604,label);
 SDL_Rect clip={u->workspace.x,u->height-55,u->workspace.w,48};thermal_paint_clip(r,&clip);text(r,font,u->workspace.x,u->height-52,u->heated_message);thermal_paint_clip(r,NULL);
}
