#include "ui.h"
#include <stdio.h>
#include <string.h>
static const cJSON *get(const cJSON *j,const char *k){return cJSON_GetObjectItemCaseSensitive(j,k);}
static const char *str(const cJSON *j,const char *k){const cJSON *v=get(j,k);return cJSON_IsString(v)?v->valuestring:"unavailable";}
static double num(const cJSON *j,const char *k){const cJSON *v=get(j,k);return cJSON_IsNumber(v)?v->valuedouble:0;}
static void text(ThermalPaint *r,TTF_Font *f,int x,int y,const char *s){(void)f;thermal_paint_text(r,x,y,s,(KitRenderColor){225,231,239,255});}
int thermal_import_draw(ThermalUi *u,ThermalPaint *r,TTF_Font *f){
 const cJSON *review=get(u->assembly.study,"import_review");if(!review&&u->study_editor.import_details)review=get(u->assembly.study,"import_info");if(!review)return 0;
 const cJSON *d=get(review,"candidate"),*receipt=get(review,"receipt");char line[512];
 text(r,f,u->workspace.x,154,get(u->assembly.study,"import_review")?"ESP import review: prior scenario and results retained":"Accepted ESP import: original bytes and producer identities retained");
 snprintf(line,sizeof line,"Exact duration %.0f us | %s",num(review,"duration_us"),cJSON_IsTrue(get(review,"grid_changed"))?"proposed grid":"matching grid");text(r,f,u->workspace.x,184,line);
 snprintf(line,sizeof line,"%.0f steps x %.0f/%.0f s",num(d,"steps"),num(d,"step_num"),num(d,"step_den"));text(r,f,u->workspace.x,208,line);
 if(u->study_editor.import_details){const char *keys[]={"source_sha256","plan_id","circuit_sha256"},*names[]={"Raw source SHA256","ESP plan identity","Circuit SHA256"};for(int i=0;i<3;i++){int y=236+i*58;const char *value=str(receipt,keys[i]);text(r,f,u->workspace.x,y,names[i]);snprintf(line,sizeof line,"%.32s",value);text(r,f,u->workspace.x,y+18,line);if(strlen(value)>32)text(r,f,u->workspace.x,y+36,value+32);}}
 else {
 int row=0;for(const cJSON *c=get(review,"components")->child;c;c=c->next){int selected=0;for(const cJSON *a=get(receipt,"allocations")->child;a;a=a->next)selected|=!strcmp(str(c,"id"),str(a,"component_id"));snprintf(line,sizeof line,"%s %s: %.12g J -> %s",selected?"[x]":"[ ]",str(c,"kind"),num(c,"energy_j"),selected?str(get(d,"layer"),"id"):"unallocated");text(r,f,u->workspace.x,310+28*row++,line);}
 }
 const char *keys[]={"allocated_energy_j","unallocated_dissipation_j","source_supply_energy_j","total_dissipation_j"},*names[]={"Deposited heat J","Unallocated dissipation J","Supply energy J (readback)","Total dissipation J"};for(int i=0;i<4;i++){snprintf(line,sizeof line,"%s: %.12g",names[i],num(receipt,keys[i]));text(r,f,u->workspace.x,414+24*i,line);}
 text(r,f,u->workspace.x,520,"Only selected dissipative components heat the member.");
 text(r,f,u->workspace.x,550,"Review inherited material properties before Run.");

 return 1;
}
