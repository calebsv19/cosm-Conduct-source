#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
typedef struct {const char *name,*group;unsigned mode,index;} Preset;
static const Preset catalog[]={
 {"Insulated heater","Basics",1,0},{"Reservoir rod","Basics",2,1},{"Contact wall","Basics",3,2},
 {"Layered wall","Assemblies / cycles",18,0},{"Insulated assembly","Assemblies / cycles",18,1},{"Heater to ambient","Assemblies / cycles",18,2},{"Heat / hold / cool","Assemblies / cycles",18,3},{"Contact cycle","Assemblies / cycles",18,4},{"Member export","Assemblies / cycles",18,5},
 {"Gas heats solid","Linked experiments",12,0},{"Solid heats gas","Linked experiments",12,1},{"Zero transfer","Linked experiments",12,2},
 {"Heated inspection","Linked experiments",38,0},{"Electrical heater","Heated studies",47,0},{"Ambient member","Heated studies",47,1},{"Stronger cooling","Heated studies",47,2}};
static int matches(const Preset *p,const char *query){char a[160],b[64];snprintf(a,sizeof a,"%s %s",p->group,p->name);snprintf(b,sizeof b,"%s",query);for(char *s=a;*s;s++)*s=(char)tolower((unsigned char)*s);for(char *s=b;*s;s++)*s=(char)tolower((unsigned char)*s);return strstr(a,b)!=NULL;}
static int visible(ThermalUi *u,int *ids){int n=0;for(int i=0;i<16;i++)if(matches(&catalog[i],u->browser.query))ids[n++]=i;return n;}
static int capacity(const ThermalUi *u){return (u->height-280)/48;}
static void reveal(ThermalUi *u){int ids[16],n=visible(u,ids),position=-1;for(int i=0;i<n;i++)if(ids[i]==u->browser.selected)position=i;if(position<0){u->browser.selected=n?ids[0]:-1;position=0;}int rows=capacity(u);if(position<u->browser.scroll)u->browser.scroll=position;if(position>=u->browser.scroll+rows)u->browser.scroll=position-rows+1;}
static void accepted_values(const ThermalUi *u,char values[5][32]){const ThermalSimParticipantPlan *p=&u->model.plan;double power=0;for(unsigned i=0;i<p->model.count;i++)power+=p->power_w[i];double v[]={p->initial_k[0],power,u->model.preset>0?p->model.end[0].temperature_k:400,u->model.preset>0?p->model.end[1].temperature_k:300,u->model.preset==2?p->model.contact[1].resistance_m2_k_per_w:0};for(int i=0;i<5;i++)snprintf(values[i],32,"%.17g",v[i]);}
int thermal_basic_pending(const ThermalUi *u){if(u->model.preset<0)return 0;char v[5][32];accepted_values(u,v);for(int i=0;i<5;i++){char *end;double d=strtod(u->model.draft[i],&end);if(!u->model.draft[i][0]||*end||d!=strtod(v[i],NULL))return 1;}return 0;}
void thermal_basic_revert(ThermalUi *u){thermal_ui_cancel(u);accepted_values(u,u->model.draft);}
static int blocked(const ThermalUi *u){return u->assembly.study_busy||u->assembly.human_draft||thermal_basic_pending(u)||cJSON_GetObjectItemCaseSensitive(u->assembly.study,"import_review")!=NULL;}
static void load(ThermalUi *u){int n=u->browser.selected;if(n<0||n>=16)return;if(blocked(u)){snprintf(u->browser.message,sizeof u->browser.message,"Apply or revert draft; finish worker/import first.");return;}const Preset *p=&catalog[n];thermal_ui_cancel(u);u->model.running=u->coupled.running=u->assembly.running=0;u->inspector_scroll=0;
 if(p->mode==47){thermal_ui_activate(u,38);if(!u->study_mode)thermal_study_activate(u,47);cJSON *a=cJSON_CreateObject();cJSON_AddNumberToObject(a,"index",p->index);cJSON *q=assembly_request(&u->assembly,"study_example",a),*reply=assembly_dispatch(&u->assembly,q);if(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(reply,"ok"))){u->study_editor.example=p->index;u->study_editor.page=0;u->study_editor.comparison=u->study_editor.import_details=0;thermal_study_load(u);}cJSON_Delete(reply);cJSON_Delete(q);
 }else{u->study_mode=0;thermal_ui_activate(u,p->mode);if(p->mode==18){u->editor.section=0;u->editor.example=(p->index+5)%6;assembly_editor_activate(u,19);assembly_editor_activate(u,25);}if(p->mode==12&&p->index)thermal_coupled_new(&u->coupled,(int)p->index,10);}
 snprintf(u->browser.message,sizeof u->browser.message,"Loaded: %s",p->name);thermal_ui_layout(u,u->width,u->height);
}
void thermal_browser_layout(ThermalUi *u){int ids[16],n=visible(u,ids),rows=capacity(u);int max=n-rows;if(max<0)max=0;if(u->browser.scroll>max)u->browser.scroll=max;if(u->browser.scroll<0)u->browser.scroll=0;
 int y=132;const char *group="";
 for(int j=0;j<rows&&j+u->browser.scroll<n;j++){int i=ids[j+u->browser.scroll];if(strcmp(group,catalog[i].group)){y+=28;group=catalog[i].group;}u->controls[99+i]=(KitUiInteractionControl){100+(unsigned)i,{12,y,184,30},1};y+=36;}

 u->controls[89]=(KitUiInteractionControl){90,{12,u->height-124,184,28},!blocked(u)&&u->browser.selected>=0&&u->browser.selected<16};
}
void thermal_browser_draw(ThermalUi *u,ThermalPaint *r){KitRenderColor c={225,231,239,255};SDL_Rect search={12,82,184,28};thermal_paint_color(r,45,56,71,255);thermal_paint_fill(r,&search);thermal_paint_clip(r,&search);thermal_paint_text(r,17,87,*u->browser.query?u->browser.query:"Search presets...",c);if(u->browser.focused){thermal_paint_color(r,89,183,247,255);thermal_paint_outline(r,&search);}thermal_paint_clip(r,NULL);
 const char *group="";for(int i=0;i<16;i++){const KitUiInteractionControl *control=&u->controls[99+i];if(control->bounds.x<0)continue;if(strcmp(group,catalog[i].group)){thermal_paint_text(r,14,(int)control->bounds.y-22,catalog[i].group,c);group=catalog[i].group;}KitUiButtonSpec spec;kit_ui_button_spec_init(&spec,catalog[i].name);spec.state=kit_ui_interaction_button_state(&u->buttons,control,u->browser.selected==i);thermal_paint_button(r,control,&spec);}

 SDL_Rect hint={12,u->height-88,184,80};thermal_paint_clip(r,&hint);thermal_paint_text(r,12,u->height-86,"Up/Down, Enter to load",c);thermal_paint_text(r,12,u->height-60,"Scroll for more presets",c);thermal_paint_text(r,12,u->height-34,u->browser.message,c);thermal_paint_clip(r,NULL);
}
int thermal_browser_activate(ThermalUi *u,unsigned id){if(id>=100&&id<116){u->browser.selected=(int)id-100;return 0;}if(id==95&&u->provenance_page)u->provenance_page--;else if(id==96&&u->provenance_page<2)u->provenance_page++;else if(id==90)load(u);else if(id==91)thermal_basic_revert(u);else if(id==93||id==94){thermal_ui_cancel(u);u->inspector_scroll+=id==93?-1:1;}return 0;}
int thermal_browser_event(ThermalUi *u,const SDL_Event *e){
 if(e->type==SDL_MOUSEWHEEL){int x,y;SDL_GetMouseState(&x,&y);if(x<208){u->browser.scroll-=e->wheel.y;thermal_ui_layout(u,u->width,u->height);return 1;}if(u->assembly_mode&&x>=u->inspector.x){thermal_ui_cancel(u);u->inspector_scroll-=e->wheel.y;thermal_ui_layout(u,u->width,u->height);return 1;}}
 if(e->type==SDL_MOUSEBUTTONDOWN&&e->button.button==SDL_BUTTON_LEFT){if(e->button.x>=12&&e->button.x<196&&e->button.y>=82&&e->button.y<110){thermal_ui_cancel(u);u->browser.focused=1;kit_ui_text_bind(&u->browser.edit,u->browser.query,sizeof u->browser.query,KIT_UI_TEXT_SINGLE_LINE);SDL_StartTextInput();SDL_Rect box={12,82,184,28};SDL_SetTextInputRect(&box);return 1;}if(u->browser.focused)thermal_ui_cancel(u);}
 if(u->browser.focused&&e->type==SDL_KEYDOWN&&(e->key.keysym.sym==SDLK_UP||e->key.keysym.sym==SDLK_DOWN)){int ids[16],n=visible(u,ids),position=0;for(int i=0;i<n;i++)if(ids[i]==u->browser.selected)position=i;if(n){position+=(e->key.keysym.sym==SDLK_UP?-1:1);if(position<0)position=0;if(position>=n)position=n-1;u->browser.selected=ids[position];reveal(u);thermal_ui_layout(u,u->width,u->height);}return 1;}
 if(u->browser.focused){KitUiTextEventResult result=kit_ui_text_event_sdl(&u->browser.edit,e);if(result.changed){u->browser.scroll=0;reveal(u);thermal_ui_layout(u,u->width,u->height);}if(result.submit){load(u);return 1;}if(result.cancel){thermal_ui_cancel(u);return 1;}return result.consumed;}
 return 0;
}
