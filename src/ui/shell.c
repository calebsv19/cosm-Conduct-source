#include "ui.h"
#include "inspection/report_attachment.h"
#include "control_labels.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const KitRenderColor ink={225,231,239,255};
static void label(ThermalPaint *r,int x,int y,const char *s){thermal_paint_text(r,x,y,s,ink);}
static void place(ThermalUi *u,unsigned id,int x,int y,int w){u->controls[id-1].bounds=(KitRenderRect){x,y,w,28};}
static void hide(ThermalUi *u,unsigned id){u->controls[id-1].id=id;u->controls[id-1].bounds=(KitRenderRect){-100,-100,1,1};}
void thermal_browser_layout(ThermalUi *);
void thermal_browser_draw(ThermalUi *,ThermalPaint *);
void thermal_shell_layout(ThermalUi *u){
 u->workspace=(SDL_Rect){224,72,u->width-518,u->height-132};u->inspector=(SDL_Rect){u->width-270,72,254,u->height-132};
 /* Keep the dispatchers' admission decisions, replace only their geometry. */
 for(unsigned i=0;i<76;i++)hide(u,i+1);
 for(unsigned i=76;i<160;i++)u->controls[i]=(KitUiInteractionControl){i+1,{-100,-100,1,1},0};
 u->count=116;int x=u->inspector.x;
 for(int i=0;i<5;i++)u->fields[i]=(SDL_Rect){-100,-100,1,1};
 place(u,11,u->width-74,12,62);
 if(!u->heated_mode){
  unsigned transport[]={5,6,7,8,9,10};for(unsigned i=0;i<6;i++)place(u,transport[i],224+88*(int)i,12,80);
 }
 if(u->heated_mode&&u->study_mode){
  unsigned ids[]={54,67,74,56,52,53,55,48,57,58,62,65,59,60,68,61,69,75,76,63,66};
  for(unsigned i=0;i<sizeof ids/sizeof *ids;i++)place(u,ids[i],x+(i%2)*128,136+(i/2)*34,120);
  place(u,47,x,76,248);place(u,49,u->workspace.x,12,110);place(u,50,u->workspace.x+118,12,110);
  place(u,51,x,u->height-108,120);place(u,64,x+128,u->height-108,120);
  StudyEditor *e=&u->study_editor;
  for(unsigned i=0;i<e->fields;i++)e->rects[i]=(SDL_Rect){u->workspace.x+(int)(i%2)*(u->workspace.w+8)/2,224+(int)(i/2)*72,(u->workspace.w-8)/2,28};
  if(cJSON_GetObjectItemCaseSensitive(u->assembly.study,"import_review")){
   for(unsigned i=47;i<76;i++)hide(u,i+1);
   unsigned review[]={70,71,72,73};for(unsigned i=0;i<4;i++)place(u,review[i],x,156+40*(int)i,248);
   u->controls[74].enabled=1;place(u,75,x,332,248);
  }
 }else if(u->heated_mode){
  unsigned ids[]={39,46,47,40,41,42,43,44,45};
  for(unsigned i=0;i<9;i++)place(u,ids[i],x,76+36*(int)i,248);
  if(u->assembly.heated_document&&u->assembly.heated_provenance){u->controls[94].enabled=u->provenance_page>0;u->controls[95].enabled=u->provenance_page<2;place(u,95,u->workspace.x,144,150);place(u,96,u->workspace.x+158,144,150);}
 }else if(u->assembly_mode){
  unsigned top[]={24,19,20,21,22,23,25,33};
  for(unsigned i=0;i<8;i++)place(u,top[i],x+(i%2)*128,76+(i/2)*32,120);
  unsigned docs[]={27,28,29,30};for(unsigned i=0;i<4;i++)place(u,docs[i],u->workspace.x+(i%2)*140,136+(i/2)*32,132);
  place(u,26,u->workspace.x+288,136,u->workspace.w-288);
  place(u,31,u->workspace.x+288,168,90);place(u,32,u->workspace.x+386,168,90);
  AssemblyEditor *e=&u->editor;int rows=(u->height-360)/54;if(rows<1)rows=1;
  int max=(int)e->fields-rows;if(max<0)max=0;if(u->inspector_scroll>max)u->inspector_scroll=max;if(u->inspector_scroll<0)u->inspector_scroll=0;
  for(unsigned i=0;i<e->fields;i++)e->rects[i]=(int)i>=u->inspector_scroll&&(int)i<u->inspector_scroll+rows?(SDL_Rect){x,282+((int)i-u->inspector_scroll)*54,248,28}:(SDL_Rect){-100,-100,1,1};
  u->controls[92].enabled=u->inspector_scroll>0;place(u,93,x,230,120);u->controls[93].enabled=u->inspector_scroll<max;place(u,94,x+128,230,120);
  if(e->section==4)for(unsigned i=34;i<=37;i++)place(u,i,u->workspace.x+(int)(i-34)*120,200,112);
 }else if(u->coupled_mode){
  for(unsigned i=13;i<=17;i++)place(u,i,x,92+(int)(i-13)*44,248);
 }else{
  int row=0;for(int i=0;i<5;i++)if(u->model.preset>=0&&(i<2||(u->model.preset>0&&i<4)||u->model.preset==2))u->fields[i]=(SDL_Rect){x,150+58*row++,248,28};
  place(u,4,x,464,120);u->controls[90].enabled=thermal_basic_pending(u);place(u,91,x+128,464,120);
 }
 thermal_browser_layout(u);
 thermal_report_layout(u);
 for(unsigned i=0;i<u->count;i++)if(u->controls[i].bounds.x<0)u->controls[i].enabled=0;
}
void thermal_shell_draw(ThermalUi *u,ThermalPaint *r){
 thermal_paint_color(r,27,34,45,255);SDL_Rect browser={0,0,208,u->height};thermal_paint_fill(r,&browser);SDL_Rect inspector={u->inspector.x-12,60,282,u->height-60};thermal_paint_fill(r,&inspector);
 thermal_paint_color(r,34,42,55,255);SDL_Rect top={208,0,u->width-208,52};thermal_paint_fill(r,&top);
 const char *title=getenv("THERMAL_APP_TITLE");
 label(r,14,18,title?title:"Conduct");
 if(u->assembly.report&&u->assembly.report->focus)label(r,14,88,"Report inspection");else thermal_browser_draw(u,r);
 for(unsigned i=0;i<128;i++){KitUiInteractionControl *c=&u->controls[i];if(c->bounds.x<0)continue;const char *name=thermal_action_labels[i+1];if(u->coupled_mode&&i==8)name="Export...";if(u->coupled_mode&&i==9)name="Replay...";if(u->heated_mode&&i==39)name=u->assembly.heated_case?"Case: restrained":"Case: free";if(!name)continue;KitUiButtonSpec spec;kit_ui_button_spec_init(&spec,name);spec.state=kit_ui_interaction_button_state(&u->buttons,c,0);thermal_paint_button(r,c,&spec);}
 if(u->assembly.report&&u->assembly.report->focus)return;
 if(!u->heated_mode&&!u->coupled_mode&&!u->assembly_mode){label(r,u->inspector.x,78,"EXPERIMENT SETUP");label(r,u->inspector.x,104,thermal_basic_pending(u)?"Draft pending":"Accepted setup");label(r,u->inspector.x,512,"Apply starts a new run.");label(r,u->inspector.x,540,"K 250–450 / power ±100 W");}
 if(u->assembly_mode)label(r,u->inspector.x,u->height-74,"Scroll to inspect more fields");
 if(u->heated_mode&&u->study_mode){label(r,u->inspector.x,112,u->assembly.study_busy?"WORKER ACTIVE":u->assembly.human_draft?"DRAFT PENDING":"STUDY ACTIONS");}
}
