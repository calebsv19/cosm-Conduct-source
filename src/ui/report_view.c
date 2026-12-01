#include "ui.h"
#include "inspection/report_attachment.h"
#include "kit_graph_timeseries.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const cJSON *g(const cJSON *j,const char *k){return cJSON_GetObjectItemCaseSensitive(j,k);}
static double number(const cJSON *r,int n){return cJSON_GetArrayItem(r,n)->valuedouble;}
static void text(ThermalPaint *r,int x,int y,const char *s){thermal_paint_text(r,x,y,s,(KitRenderColor){225,231,239,255});}
static void place(ThermalUi *u,unsigned id,int x,int y,int w,int enabled){u->controls[id-1]=(KitUiInteractionControl){id,{x,y,w,28},enabled};}
void thermal_report_layout(ThermalUi *u){
 u->count=128;place(u,117,12,u->height-164,184,1);
 if(!u->assembly.report||!u->assembly.report->focus)return;
 for(unsigned i=0;i<117;i++)if(i!=116)u->controls[i]=(KitUiInteractionControl){i+1,{-100,-100,1,1},0};
 for(int i=0;i<5;i++)u->fields[i]=(SDL_Rect){-100,-100,1,1};
 int x=u->inspector.x,loaded=u->assembly.report->document!=NULL;
 place(u,118,x,u->height-108,248,1);place(u,119,x,92,248,1);
 place(u,121,x,178,120,loaded&&u->assembly.report->sample>0);place(u,122,x+128,178,120,loaded&&u->assembly.report->sample+1<(unsigned)cJSON_GetArraySize(g(u->assembly.report->document,"rows")));
 place(u,126,x,216,120,loaded);place(u,127,x+128,216,120,loaded);
 place(u,123,x,254,248,loaded);place(u,124,x,292,248,loaded);place(u,125,x,330,248,loaded&&u->assembly.report->sample>0);
}
static int command(ThermalUi *u,const char *op,cJSON *args){cJSON_AddNumberToObject(args,"expected_report_revision",(double)receiver_report_revision(&u->assembly));cJSON *q=assembly_request(&u->assembly,op,args),*reply=assembly_dispatch(&u->assembly,q);int ok=cJSON_IsTrue(g(reply,"ok"));snprintf(u->report_message,sizeof u->report_message,"%s",ok?"Report action accepted; simulation and draft unchanged.":"Refused: stale/corrupt/incompatible input; prior view retained.");cJSON_Delete(q);cJSON_Delete(reply);return ok;}
int thermal_report_activate(ThermalUi *u,unsigned id){
 if(id==117){if(!u->assembly.report){u->assembly.report=calloc(1,sizeof(*u->assembly.report));u->assembly.report->revision=1;}u->assembly.report->focus=1;u->assembly.report->revision++;return 0;}
 ReceiverReportAttachment *a=u->assembly.report;if(!a)return 0;
 if(id==118){a->focus=0;a->revision++;return 0;}
 if(id==119||id==125)return (int)id;
 cJSON *args=cJSON_CreateObject();const char *op="report_select";
 if(id==120){cJSON_AddNumberToObject(args,"index",u->report_example++%4);op="report_example";}
 else if(!a->document){cJSON_Delete(args);return 0;}
 else if(id==121||id==122)cJSON_AddNumberToObject(args,"sample",id==121&&a->sample?a->sample-1:id==122&&a->sample+1<(unsigned)cJSON_GetArraySize(g(a->document,"rows"))?a->sample+1:a->sample);
 else if(id==126||id==127)cJSON_AddNumberToObject(args,"sample",id==126?0:cJSON_GetArraySize(g(a->document,"rows"))-1);
 else if(id==123)cJSON_AddNumberToObject(args,"cell",!a->cell);
 else if(id==124){u->report_provenance=!u->report_provenance;cJSON_Delete(args);return 0;}
 else{cJSON_Delete(args);return 0;}
 command(u,op,args);return 0;
}
int thermal_report_file(ThermalUi *u,unsigned intent,const char *path){
 int ok=0;if(intent==119)ok=receiver_report_open(&u->assembly,path,NULL);
 else{cJSON *args=cJSON_CreateObject();cJSON_AddStringToObject(args,"path",path);ok=command(u,"report_export",args);}
 snprintf(u->report_message,sizeof u->report_message,"%s",ok?"External report accepted. No draft, result or model-time change.":"Report refused; existing view and authored/live states retained.");return ok;
}
static void hash_lines(ThermalPaint *r,int x,int y,const char *title,const cJSON *value){char line[80];text(r,x,y,title);const char *v=cJSON_IsString(value)?value->valuestring:"unavailable";snprintf(line,sizeof line,"%.32s",v);text(r,x,y+24,line);if(strlen(v)>32)text(r,x,y+48,v+32);}
void thermal_report_draw(ThermalUi *u,ThermalPaint *r){
 ReceiverReportAttachment *a=u->assembly.report;const cJSON *doc=a?a->document:NULL;char label[256];int x=u->workspace.x,y=76;
 text(r,x,y,"EXTERNAL RECEIVER REPORT");text(r,x,y+28,"Accounting checked / NOT native verified");
 if(!doc){text(r,x,y+70,"Open a frozen report folder.");text(r,x,y+100,"Report viewing preserves drafts and live results.");return;}
 const cJSON *coverage=g(doc,"coverage"),*rows=g(doc,"rows"),*row=cJSON_GetArrayItem(rows,(int)a->sample);unsigned count=(unsigned)cJSON_GetArraySize(rows);
 snprintf(label,sizeof label,"%s HISTORY: %u of %.0f observations",g(coverage,"status")->valuestring,count,g(coverage,"expected_observations")->valuedouble);text(r,x,132,label);
 snprintf(label,sizeof label,"%s / %s",g(doc,"profile")->valuestring,g(doc,"case")->valuestring);text(r,x,158,label);
 snprintf(label,sizeof label,"Sample %u | exact %.0f/%.0f s | %s cell",a->sample,number(row,1),number(row,2),a->cell?"BACK":"FRONT");text(r,x,186,label);
 if(u->report_provenance){const cJSON *p=g(doc,"provenance");hash_lines(r,x,228,"Report manifest SHA256",g(doc,"manifest_sha256"));hash_lines(r,x,316,"Producer source SHA256",g(p,"producer_source_sha256"));hash_lines(r,x,404,"Physical fixture SHA256",g(p,"fixture_sha256"));}
 else{
  const char *names[]={"Signed supplied J","Selected cell enthalpy J","Rise above reference K (E/C)","Change from initial K (deltaE/C)","Absolute K (may round)"};
  double values[]={number(row,3),number(row,4+(int)a->cell),number(row,6+(int)a->cell),number(row,8+(int)a->cell),number(row,10+(int)a->cell)};
  for(unsigned i=0;i<5;i++){snprintf(label,sizeof label,"%s: %.17g",names[i],values[i]);text(r,x,220+28*(int)i,label);}
  float times[65],rise[65];double scale=0;for(unsigned i=0;i<count;i++){double v=fabs(number(cJSON_GetArrayItem(rows,(int)i),6+(int)a->cell));if(v>scale)scale=v;}if(!scale)scale=1;
  unsigned graph_count=count<65?count:65;for(unsigned i=0;i<graph_count;i++){unsigned at=i*(count-1)/(graph_count-1);const cJSON *v=cJSON_GetArrayItem(rows,(int)at);times[i]=(float)(number(v,1)/number(v,2));rise[i]=(float)(number(v,6+(int)a->cell)/scale);}
  KitRenderCommand commands[2048];KitRenderCommandBuffer buffer={commands,2048,0};KitRenderFrame frame={(unsigned)u->width,(unsigned)u->height,&buffer};KitGraphTsSeries series={times,rise,graph_count,"E/C",{89,183,247,255}};KitGraphTsView view={0,times[graph_count-1]>0?times[graph_count-1]:1,0,1.1f};KitGraphTsStyle style;kit_graph_ts_style_default(&style);style.show_legend=0;style.show_hover_label=0;
  kit_graph_ts_draw_plot(&frame,(KitRenderRect){x,390,u->workspace.w,u->height-475},&series,1,&view,&style);thermal_paint_graph(r,&frame);snprintf(label,sizeof label,"Rise graph: 1 vertical unit = %.8g K",scale);text(r,x,364,label);
 }
 const cJSON *off=g(doc,"heater_off_time");snprintf(label,sizeof label,"Heater off %.0f/%.0f s; interface heat may continue.",g(off,"num")->valuedouble,g(off,"den")->valuedouble);text(r,x,u->height-76,label);
 text(r,u->inspector.x,382,"Report state is separate.");text(r,u->inspector.x,410,"No solve / no native admission.");text(r,u->inspector.x,438,"Export uses selected prefix.");text(r,u->inspector.x,466,"Partial history stays labeled.");
 thermal_paint_clip(r,&u->workspace);text(r,x,u->height-46,u->report_message);thermal_paint_clip(r,NULL);
}
