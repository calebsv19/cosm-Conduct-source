#include "ui.h"
#include "kit_viz.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const cJSON *get(const cJSON *j,const char *k){return cJSON_GetObjectItemCaseSensitive(j,k);}
static void text(ThermalPaint *r,TTF_Font *f,int x,int y,const char *s){(void)f;thermal_paint_text(r,x,y,s,(KitRenderColor){225,231,239,255});}
static int dispatch(ThermalUi *u,const char *op,cJSON *args){cJSON *req=assembly_request(&u->assembly,op,args),*reply=assembly_dispatch(&u->assembly,req);int ok=cJSON_IsTrue(get(reply,"ok"));cJSON_Delete(req);cJSON_Delete(reply);return ok;}
static void leaves(StudyEditor *e,cJSON *node,const char *path){
 if(e->total>=96)return;
 if(cJSON_IsObject(node)){for(cJSON *v=node->child;v;v=v->next){if(!strcmp(v->string,"schema")||!strcmp(v->string,"source_sha256")||!strcmp(v->string,"expected_plan_id")||!strcmp(v->string,"source_path"))continue;char key[128];snprintf(key,sizeof key,"%s%s%s",path,*path?".":"",v->string);leaves(e,v,key);}return;}
 if(cJSON_IsArray(node)&&strcmp(path,"samples")&&strcmp(path,"electrical.allocations")){unsigned i=0;for(cJSON *v=node->child;v;v=v->next){char key[128];snprintf(key,sizeof key,"%s[%u]",path,i++);leaves(e,v,key);}return;}
 unsigned n=e->total++;e->nodes[n]=node;snprintf(e->labels[n],sizeof e->labels[n],"%.95s",path);
}
static void fill(ThermalUi *u){StudyEditor *e=&u->study_editor;e->total=0;if(e->draft){const char *order[]={"name","length_m","area_m2","cells","steps","step_num","step_den","samples","assembly_id","layer","ends","material","section","stress_free_temperature_k","expansion_per_k","magnification","mechanical_source","electrical"};for(unsigned n=0;n<18;n++){cJSON *v=cJSON_GetObjectItemCaseSensitive(e->draft,order[n]);if(v)leaves(e,v,order[n]);}}if(e->page*8>=e->total)e->page=0;e->fields=e->total-e->page*8;if(e->fields>8)e->fields=8;
 for(unsigned i=0;i<e->fields;i++){cJSON *v=e->nodes[e->page*8+i];char *s=cJSON_IsString(v)?NULL:assembly_print_exact(v);snprintf(e->values[i],sizeof e->values[i],"%s",s?s:v->valuestring);free(s);}}
void thermal_study_load(ThermalUi *u){if(u->assembly.human_draft)return;StudyEditor *e=&u->study_editor;cJSON_Delete(e->draft);e->draft=cJSON_Duplicate(get(u->assembly.study,"draft"),1);fill(u);}
static int store(ThermalUi *u){StudyEditor *e=&u->study_editor;
 for(unsigned i=0;i<e->fields;i++){cJSON *old=e->nodes[e->page*8+i];cJSON *v=cJSON_IsString(old)?cJSON_CreateString(e->values[i]):cJSON_ParseWithOpts(e->values[i],NULL,1);if(!v||cJSON_IsObject(v)||(!cJSON_IsNumber(v)&&!cJSON_IsArray(v)&&!cJSON_IsString(v))){cJSON_Delete(v);snprintf(u->assembly.study_message,sizeof u->assembly.study_message,"Invalid field JSON; fix the human draft or discard it.");return 0;}
  /* Locate parent without trusting a textual JSON path. */
  cJSON *stack[128];unsigned n=0;stack[n++]=e->draft;int found=0;while(n&&!found){cJSON *p=stack[--n];for(cJSON *q=p->child;q;q=q->next){if(q==old){if(cJSON_IsObject(p))cJSON_ReplaceItemInObjectCaseSensitive(p,q->string,v);else{int index=0;for(cJSON *a=p->child;a!=q;a=a->next)index++;cJSON_ReplaceItemInArray(p,index,v);}found=1;break;}if((cJSON_IsObject(q)||cJSON_IsArray(q))&&n<128)stack[n++]=q;}}
  if(!found){cJSON_Delete(v);return 0;}
 }
 fill(u);return 1;
}
static int apply(ThermalUi *u){if(!store(u))return 0;int pending=u->assembly.human_draft;u->assembly.human_draft=0;cJSON *a=cJSON_CreateObject();cJSON_AddItemToObject(a,"scenario",cJSON_Duplicate(u->study_editor.draft,1));int ok=dispatch(u,"study_replace",a);if(!ok)u->assembly.human_draft=pending;else thermal_study_load(u);thermal_ui_cancel(u);return ok;}
void thermal_study_layout(ThermalUi *u){
 StudyEditor *e=&u->study_editor;u->count=76;for(unsigned i=38;i<76;i++)u->controls[i]=(KitUiInteractionControl){i+1,{-100,-100,1,1},0};
 unsigned ids[]={48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68};
 for(unsigned i=0;i<21;i++){unsigned id=ids[i];float x=i<10?20:u->workspace.x+170*(float)((i-10)%4),y=i<10?254+31*(float)i:132+42*(float)((i-10)/4);u->controls[id-1]=(KitUiInteractionControl){id,{x,y,i<10?260:160,i<10?28:32},1};}
 for(unsigned i=0;i<e->fields;i++)e->rects[i]=(SDL_Rect){u->workspace.x+(int)(i%2)*(u->workspace.w)/2,308+(int)(i/2)*75,(u->workspace.w-20)/2,30};
 u->controls[46]=(KitUiInteractionControl){47,{20,210,160,32},!u->assembly.study_busy&&!u->assembly.human_draft};
 u->controls[10].bounds=(KitRenderRect){20,(float)(u->height-40),160,30};u->controls[17].bounds=(KitRenderRect){20,(float)(u->height-74),160,28};u->controls[11].bounds=(KitRenderRect){20,(float)(u->height-108),160,28};
 int busy=u->assembly.study_busy,pending=u->assembly.human_draft;
 for(unsigned i=47;i<68;i++)u->controls[i].enabled=!busy;
 u->controls[55].enabled=busy; /* cancel */
 if(pending){for(unsigned i=47;i<68;i++)if(i!=48&&i!=49&&i!=50&&i!=63)u->controls[i].enabled=0;}
 u->controls[68]=(KitUiInteractionControl){69,{820,216,160,32},!busy&&!pending};
 u->controls[73]=(KitUiInteractionControl){74,{u->workspace.x,216,160,32},!busy&&!pending&&e->draft};
 u->controls[65].bounds.x=-100; /* duplicate compare slot becomes thermal-only Run */
 u->controls[74]=(KitUiInteractionControl){75,{u->workspace.x,90,210,32},!busy&&!pending&&get(u->assembly.study,"import_info")};
 u->controls[75]=(KitUiInteractionControl){76,{540,90,250,32},!busy&&!pending&&get(u->assembly.study,"previous_draft")};
 if(get(u->assembly.study,"import_review")){
  for(unsigned i=47;i<76;i++){u->controls[i].bounds.x=-100;u->controls[i].enabled=0;}
  for(unsigned i=69;i<73;i++)u->controls[i]=(KitUiInteractionControl){i+1,{u->workspace.x+170*(float)(i-69),132,160,32},!busy&&!pending};
 }
 u->controls[65].enabled=!busy&&get(u->assembly.study,"result")&&!pending;
 u->controls[66].enabled=!busy&&get(u->assembly.study,"result")&&!pending;
 u->controls[64].enabled=!busy&&get(u->assembly.study,"baseline")&&get(u->assembly.study,"result")&&!pending;
}
int thermal_study_activate(ThermalUi *u,unsigned id){StudyEditor *e=&u->study_editor;cJSON *a=NULL;
 if(id==70||id==71){a=cJSON_CreateObject();cJSON *ids=cJSON_CreateArray();const cJSON *review=get(u->assembly.study,"import_review"),*components=get(review,"components");for(const cJSON *c=components?components->child:NULL;c;c=c->next){const cJSON *kind=get(c,"kind");if(id==71||(cJSON_IsString(kind)&&!strcmp(kind->valuestring,"load_resistor")))cJSON_AddItemToArray(ids,cJSON_Duplicate(get(c,"id"),1));}cJSON_AddItemToObject(a,"component_ids",ids);dispatch(u,"study_import_select",a);return 0;}
 if(id==72||id==73||id==76){const char *op=id==72?"study_import_accept":id==73?"study_import_cancel":"study_import_restore";if(dispatch(u,op,NULL)){thermal_study_load(u);e->import_details=id==72;e->comparison=id==73?e->import_previous_comparison:0;}return 0;}
 if(id==75){e->import_details=!e->import_details;return 0;}
 if(id==69||id==74){thermal_ui_cancel(u);return (int)id;}
 if(id==47){u->study_mode=!u->study_mode;if(u->study_mode&&!u->assembly.study){a=cJSON_CreateObject();cJSON_AddNumberToObject(a,"index",0);dispatch(u,"study_example",a);}thermal_study_load(u);return 0;}
 if(id==48){a=cJSON_CreateObject();cJSON_AddNumberToObject(a,"index",++e->example%3);if(dispatch(u,"study_example",a))thermal_study_load(u);}
 else if(id==49||id==50){if(e->comparison){unsigned pages=((unsigned)cJSON_GetArraySize(get(get(u->assembly.study,"comparison"),"changes"))+2)/3;if(!pages)pages=1;e->page=(e->page+pages+(id==49?-1:1))%pages;return 0;}thermal_ui_cancel(u);if(store(u)){unsigned pages=(e->total+7)/8;if(!pages)pages=1;e->page=(e->page+pages+(id==49?-1:1))%pages;fill(u);}}
 else if(id==51)apply(u);
 else if(id==52||id==53||id==54||id==59||id==60||id==61||id==67||id==68){thermal_ui_cancel(u);return (int)id;}
 else if(id==55){a=cJSON_CreateObject();cJSON *draft=cJSON_Duplicate(get(u->assembly.study,"draft"),1);if(draft){const cJSON *name=get(draft,"name");char value[96];snprintf(value,sizeof value,"%.80s variant",name->valuestring);cJSON_AddStringToObject(a,"name",value);if(dispatch(u,"study_clone",a))thermal_study_load(u);}else cJSON_Delete(a);cJSON_Delete(draft);}
 else if(id==56)dispatch(u,"study_cancel",NULL);
 else if(id==57)dispatch(u,"study_keep",NULL);
 else if(id==58){if(dispatch(u,"study_compare",NULL))e->comparison=1;e->page=0;}
 else if(id==62){const cJSON *p=get(u->assembly.study,"result");if(cJSON_IsString(p)&&thermal_heated_file(u,p->valuestring))u->study_mode=0;}
 else if(id==63){e->comparison=!e->comparison;}
 else if(id==64){thermal_ui_cancel(u);u->assembly.human_draft=0;thermal_study_load(u);}
 else if(id==65){const cJSON *p=get(u->assembly.study,"baseline");if(cJSON_IsString(p)&&thermal_heated_file(u,p->valuestring))u->study_mode=0;}
 else if(id==66){if(dispatch(u,"study_compare",NULL))e->comparison=1;e->page=0;}
 return 0;
}
int thermal_study_file(ThermalUi *u,unsigned intent,const char *path){const char *op=intent==69?"study_import_esp":intent==74?"study_run":intent==52?"study_save":intent==53?"study_open":intent==54?"study_run":intent==59?"study_export":intent==60?"study_replay":intent==61?"study_ledger":intent==68?"study_result":"study_resume";
 cJSON *a=cJSON_CreateObject();cJSON_AddStringToObject(a,intent==67?"output":"path",path);if(intent==74)cJSON_AddStringToObject(a,"stop_after","thermal");if(intent==67){const cJSON *p=get(u->assembly.study,"result");if(!cJSON_IsString(p)){cJSON_Delete(a);return 0;}cJSON_AddStringToObject(a,"path",p->valuestring);}int prior=u->study_editor.comparison;int ok=dispatch(u,op,a);if(ok){if(intent==69){u->study_editor.import_previous_comparison=prior;u->study_editor.comparison=0;}thermal_study_load(u);if(intent==60){u->study_editor.comparison=1;u->study_editor.page=0;}}return ok;}
int thermal_study_event(ThermalUi *u,const SDL_Event *event){StudyEditor *e=&u->study_editor;
 if(u->field>=0){KitUiTextEventResult result=kit_ui_text_event_sdl(&u->edit,event);if(result.changed)u->assembly.human_draft=1;if(result.submit){thermal_ui_cancel(u);apply(u);return 1;}if(result.cancel){thermal_ui_cancel(u);return 1;}if(result.consumed)return 1;}
 if(!get(u->assembly.study,"import_review")&&!e->import_details&&!e->comparison&&!u->assembly.study_busy&&event->type==SDL_MOUSEBUTTONDOWN&&event->button.button==SDL_BUTTON_LEFT){SDL_Point p={event->button.x,event->button.y};for(unsigned i=0;i<e->fields;i++)if(SDL_PointInRect(&p,&e->rects[i])){thermal_ui_cancel(u);u->field=(int)i;kit_ui_text_bind(&u->edit,e->values[i],sizeof e->values[i],KIT_UI_TEXT_SINGLE_LINE);kit_ui_text_command(&u->edit,KIT_UI_TEXT_SELECT_ALL,0);SDL_StartTextInput();SDL_SetTextInputRect(&e->rects[i]);return 1;}}
 return 0;
}
static double number(const cJSON *j,const char *k){const cJSON *v=get(j,k);return cJSON_IsNumber(v)?v->valuedouble:0;}
void thermal_study_draw(ThermalUi *u,ThermalPaint *r,TTF_Font *font){StudyEditor *e=&u->study_editor;char line[512];
 text(r,font,u->workspace.x,76,"Heated study / scenario editor");text(r,font,u->workspace.x,104,"One-way response / exact-time A-B comparison");
 SDL_Rect clip={u->workspace.x,140,u->workspace.w,u->height-205};thermal_paint_clip(r,&clip);
 int importing=thermal_import_draw(u,r,font);if(importing){}else if(e->comparison){const cJSON *comp=get(u->assembly.study,"comparison");if(!comp){text(r,font,u->workspace.x,160,"Run a baseline, Keep as A, clone/edit and run B, then Compare.");}else{
  const cJSON *rows=get(comp,"samples"),*last=cJSON_GetArrayItem(rows,cJSON_GetArraySize(rows)-1),*a=get(last,"baseline_summary"),*b=get(last,"candidate_summary");
  text(r,font,u->workspace.x,154,"A = baseline / B = candidate / difference = B - A");
  const char *keys[]={"maximum_temperature_k","source_j","stored_change_j","boundary_into_j","free_tip_m","restrained_reaction_n","compression_pa"};const char *labels[]={"Maximum temperature K","Deposited heat J","Stored energy change J","Boundary heat into body J","Free tip displacement m","Restrained reaction N","Compression Pa"};
  int start=u->workspace.x,width=u->workspace.w,label_width=width*44/100,value_width=(width-label_width)/3;
  const char *headings[]={"A","B","B - A"};for(int j=0;j<3;j++)text(r,font,start+label_width+j*value_width,180,headings[j]);
  for(unsigned i=0;i<7;i++){int y=206+(int)i*24;SDL_Rect cell={start,y,label_width,24};thermal_paint_clip(r,&cell);text(r,font,start,y,labels[i]);double av=number(a,keys[i]),bv=number(b,keys[i]),values[]={av,bv,bv-av};for(int j=0;j<3;j++){cell=(SDL_Rect){start+label_width+j*value_width,y,value_width,24};thermal_paint_clip(r,&cell);int tw,th;for(int precision=6;precision>=1;precision--){snprintf(line,sizeof line,"%.*g",precision,values[j]);thermal_paint_measure(r,line,&tw,&th);if(tw<=cell.w-4)break;}text(r,font,cell.x,y,line);}}thermal_paint_clip(r,&clip);
  const cJSON *changes=get(comp,"changes");snprintf(line,sizeof line,"%d authored differences | shared heat scale %.6g .. %.6g K",cJSON_GetArraySize(changes),cJSON_GetArrayItem(get(comp,"temperature_scale_k"),0)->valuedouble,cJSON_GetArrayItem(get(comp,"temperature_scale_k"),1)->valuedouble);text(r,font,u->workspace.x,382,line);
  for(int i=0;i<3&&(int)(e->page*3)+i<cJSON_GetArraySize(changes);i++){const cJSON *v=cJSON_GetArrayItem(changes,(int)(e->page*3)+i);snprintf(line,sizeof line,"Changed: %.90s",get(v,"field")->valuestring);text(r,font,u->workspace.x,410+20*i,line);}
  /* Exact stored histories: two lines on one temperature/time scale. */
  double low=cJSON_GetArrayItem(get(comp,"temperature_scale_k"),0)->valuedouble,high=cJSON_GetArrayItem(get(comp,"temperature_scale_k"),1)->valuedouble;high=fmax(high,low+1e-9);double end=number(last,"time_num")/number(last,"time_den");
  for(unsigned which=0;which<2;which++){thermal_paint_color(r,which?255:89,which?175:183,which?80:247,255);double px=0,py=0;int index=0;for(const cJSON *row=rows->child;row;row=row->next){double x=u->workspace.x+10+(u->workspace.w-20)*(number(row,"time_num")/number(row,"time_den"))/end,y=u->height-100-50*(number(get(row,which?"candidate_summary":"baseline_summary"),"maximum_temperature_k")-low)/(high-low);if(index++)thermal_paint_line(r,(int)px,(int)py,(int)x,(int)y);px=x;py=y;}}
  text(r,font,u->workspace.x,u->height-90,"Exact stored temperature history: blue A / orange B; no interpolation in comparison.");
 }}else if(!e->draft)text(r,font,u->workspace.x,160,"Choose an example or open an editable heated scenario.");else{
  snprintf(line,sizeof line,"Page %u/%u | SI units | Apply validates; Discard restores",e->page+1,(e->total+7)/8);text(r,font,u->workspace.x,154,line);
  for(unsigned i=0;i<e->fields;i++){SDL_Rect rect=e->rects[i];SDL_Rect heading={rect.x,rect.y-22,rect.w,22};thermal_paint_clip(r,&heading);text(r,font,rect.x,rect.y-22,e->labels[e->page*8+i]);thermal_paint_clip(r,&clip);thermal_paint_color(r,45,56,71,255);thermal_paint_fill(r,&rect);SDL_Rect field_clip=rect;thermal_paint_clip(r,&field_clip);text(r,font,rect.x+5,rect.y+4,e->values[i]);if(u->field==(int)i){thermal_paint_color(r,89,183,247,255);thermal_paint_outline(r,&rect);size_t n=u->edit.cursor;if(n>=sizeof e->values[i])n=sizeof e->values[i]-1;char prefix[512];memcpy(prefix,e->values[i],n);prefix[n]=0;int w,h;thermal_paint_measure(r,prefix,&w,&h);thermal_paint_line(r,rect.x+5+w,rect.y+3,rect.x+5+w,rect.y+25);}thermal_paint_clip(r,&clip);}
 }
 if(!e->comparison&&!importing)text(r,font,u->workspace.x,u->height-100,"End kind: 0 insulated / 1 fixed K / 2 ambient; cv J/(m3 K), k W/(m K).");
 thermal_paint_clip(r,NULL);SDL_Rect footer={u->workspace.x,u->height-60,u->workspace.w,55};thermal_paint_clip(r,&footer);text(r,font,u->workspace.x,u->height-58,u->assembly.study_message);text(r,font,u->workspace.x,u->height-32,u->assembly.study_busy?"Local worker active. Cancel retains accepted results; inspect any interrupted output.":u->assembly.human_draft?"Human draft pending: agent mutations refuse until Apply or Discard.":"Illustrative properties. Save variants to new paths; accepted results are immutable.");thermal_paint_clip(r,NULL);
}
