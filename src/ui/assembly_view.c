#include "ui.h"
#include "kit_graph_timeseries.h"
#include "kit_viz.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static void text(ThermalPaint *r,TTF_Font *f,int x,int y,const char *s){(void)f;thermal_paint_text(r,x,y,s,(KitRenderColor){225,231,239,255});}
static void clipped(ThermalPaint *r,TTF_Font *f,SDL_Rect box,int y,const char *s){thermal_paint_clip(r,&box);text(r,f,box.x+4,y,s);thermal_paint_clip(r,NULL);}
static void results(ThermalUi *u,ThermalPaint *r,TTF_Font *font){
 AssemblyEditor *e=&u->editor;const AssemblyTrace *t=&u->assembly.trace;unsigned probe=e->layer<t->scenario.layers?e->layer:0;unsigned sample=e->sample<t->count?e->sample:t->count-1;const AssemblySample *s=&t->sample[sample];char label[256];
 unsigned cells=0;double length=0,low=1e6,high=0;for(unsigned i=0;i<t->scenario.layers;i++){cells+=t->scenario.layer[i].cells;length+=t->scenario.layer[i].thickness_m;low=fmin(low,t->scenario.layer[i].min_k);high=fmax(high,t->scenario.layer[i].max_k);}if(e->cell>=cells)e->cell=0;
 float temperatures[ASM_CELLS];uint8_t rgba[ASM_CELLS*4];for(unsigned i=0;i<cells;i++)temperatures[i]=(float)s->temperature_k[i];kit_viz_build_heatmap_rgba(temperatures,cells,1,(float)low,(float)high,KIT_VIZ_COLORMAP_HEAT,rgba,sizeof rgba);
 double x=u->workspace.x;unsigned cell=0;for(unsigned i=0;i<t->scenario.layers;i++)for(unsigned n=0;n<t->scenario.layer[i].cells;n++){
  double width=(u->workspace.w)*t->scenario.layer[i].thickness_m/t->scenario.layer[i].cells/length;SDL_Rect rect={(int)x,250,(int)ceil(width),50};thermal_paint_color(r,rgba[4*cell],rgba[4*cell+1],rgba[4*cell+2],255);thermal_paint_fill(r,&rect);thermal_paint_color(r,cell==e->cell?255:20,cell==e->cell?255:20,cell==e->cell?255:20,255);thermal_paint_outline(r,&rect);x+=width;cell++;
 }
 snprintf(label,sizeof label,"Length %.5g m | area %.5g m2 | colors %.5g..%.5g K | click a cell",length,t->scenario.area_m2,low,high);text(r,font,u->workspace.x,224,label);
 snprintf(label,sizeof label,"Cell %u: %.7g K; stored %.7g J | selected layer %s mean %.7g K",e->cell,s->temperature_k[e->cell],s->energy_j[e->cell],t->scenario.layer[probe].id,assembly_mean(t,sample,probe));text(r,font,u->workspace.x,312,label);
 double change=0;for(unsigned i=0;i<cells;i++)change+=s->energy_j[i]-t->sample[0].energy_j[i];double left=s->faces_j[0],right=-s->faces_j[cells];
 snprintf(label,sizeof label,"Heating %.7g J | sink %.7g J | left %.7g J | right %.7g J",s->source_j,s->sink_j,left,right);text(r,font,u->workspace.x,338,label);
 snprintf(label,sizeof label,"Stored change %.7g J | balance residual %.3g J",change,change-s->source_j+s->sink_j-left-right);text(r,font,u->workspace.x,364,label);
 double power=sample?(s->faces_j[e->cell]-t->sample[sample-1].faces_j[e->cell])*t->scenario.step_den/t->scenario.step_num:0;
 snprintf(label,sizeof label,"Cell left-face window-average flow %.7g W | flux %.7g W/m2",power,power/t->scenario.area_m2);text(r,font,u->workspace.x,390,label);
 cJSON *comparison=assembly_comparison(t,&u->assembly.reference);
 if(comparison){const cJSON *values=cJSON_GetObjectItemCaseSensitive(comparison,"layer_max_delta_k"),*v=cJSON_GetArrayItem(values,(int)probe);snprintf(label,sizeof label,"Baseline: exact common-time layer difference max %.7g K",v->valuedouble);}
 else snprintf(label,sizeof label,"Finish -> Keep reference -> edit one parameter -> Apply -> Run.");text(r,font,u->workspace.x,416,label);cJSON_Delete(comparison);
 text(r,font,u->workspace.x,440,"Layer mean vs model time: cyan current; orange retained baseline");
 float times[2][ASM_STEPS+1],values[2][ASM_STEPS+1];KitGraphTsSeries series[2];unsigned series_count=1;low=1e6;high=0;
 for(unsigned i=0;i<t->count;i++){times[0][i]=(float)((double)i*t->scenario.step_num/t->scenario.step_den);values[0][i]=(float)assembly_mean(t,i,probe);low=fmin(low,values[0][i]);high=fmax(high,values[0][i]);}
 series[0]=(KitGraphTsSeries){times[0],values[0],t->count,"Current layer",{89,183,247,255}};
 if(assembly_comparable(t,&u->assembly.reference)){const AssemblyTrace *ref=&u->assembly.reference;for(unsigned i=0;i<ref->count;i++){times[1][i]=(float)((double)i*ref->scenario.step_num/ref->scenario.step_den);values[1][i]=(float)assembly_mean(ref,i,probe);low=fmin(low,values[1][i]);high=fmax(high,values[1][i]);}series[1]=(KitGraphTsSeries){times[1],values[1],ref->count,"Baseline layer",{247,168,89,255}};series_count=2;}
 low-=1;high+=1;KitRenderCommand commands[4096];KitRenderCommandBuffer buffer={commands,4096,0};KitRenderFrame frame={(unsigned)u->width,(unsigned)u->height,&buffer};KitGraphTsView view={0,(float)((double)t->scenario.steps*t->scenario.step_num/t->scenario.step_den),(float)low,(float)high};KitGraphTsStyle style;kit_graph_ts_style_default(&style);style.show_legend=style.show_hover_label=0;style.max_render_points=512;KitRenderRect plot={u->workspace.x,460,(float)(u->workspace.w),(float)(u->height-550)};kit_graph_ts_draw_plot(&frame,plot,series,series_count,&view,&style);thermal_ui_paint_frame(r,&frame);
 snprintf(label,sizeof label,"%.5g K",high);text(r,font,u->workspace.x+5,466,label);snprintf(label,sizeof label,"%.5g K",low);text(r,font,u->workspace.x+5,u->height-115,label);text(r,font,u->workspace.x+5,u->height-80,"0 s");snprintf(label,sizeof label,"%.5g s",view.x_max);text(r,font,u->workspace.x+u->workspace.w-95,u->height-80,label);
}
void assembly_editor_draw(ThermalUi *u,ThermalPaint *r,void *font_pointer){
 TTF_Font *font=font_pointer;AssemblyEditor *e=&u->editor;char label[256];const char *sections[]={"Setup","Selected layer","End boundaries","Results","Power cycle"};
 snprintf(label,sizeof label,"%s | %s",u->assembly.trace.scenario.name,sections[e->section]);text(r,font,u->workspace.x,76,label);
 snprintf(label,sizeof label,"%s | model step %u/%u | command revision %llu%s",u->assembly.replay?"READ-ONLY REPLAY":u->assembly.running?"RUNNING":"PAUSED",u->assembly.trace.count-1,u->assembly.trace.scenario.steps,(unsigned long long)u->assembly.revision,u->assembly.human_draft?" | DRAFT PENDING":"");text(r,font,u->workspace.x,104,label);
 snprintf(label,sizeof label,"Layer %u/%u: %s",e->layer+1,e->draft.layers,e->draft.layer[e->layer].id);clipped(r,font,(SDL_Rect){u->inspector.x,204,246,24},204,label);
 results(u,r,font);
 if(e->section!=3){
  const char *global[]={"Scenario name","Area m2","Step numerator s","Step denominator","Number of steps","Assembly identity","Axis: along_member / through_thickness / unassigned"};
  const char *layer[]={"Layer identity","Property source / status","Thickness m","Cells (1..16)","Minimum K","Maximum K","Cv at min J/(m3 K)","Cv at max J/(m3 K)","k at min W/(m K)","k at max W/(m K)","Initial K","Total layer power W","Left contact m2 K/W"};
  const char *ends[]={"Left kind: 0 ins / 1 T / 2 film","Left reservoir / ambient K","Left authored h W/(m2 K)","Left added contact m2 K/W","Right kind: 0 ins / 1 T / 2 film","Right reservoir / ambient K","Right authored h W/(m2 K)","Right added contact m2 K/W"};
  if(e->section==4){snprintf(label,sizeof label,"Phase %u/%u: [previous end, end) steps; power is total layer W",e->phase+1,e->draft.phases);text(r,font,u->workspace.x,202,label);}

  for(unsigned i=0;i<e->fields;i++){if(e->rects[i].x<0)continue;SDL_Rect box=e->rects[i],heading={box.x,box.y-22,box.w,22};char phase_label[100];snprintf(phase_label,sizeof phase_label,i?"Layer %u total W":"Exclusive end step",i);clipped(r,font,heading,box.y-22,e->section==4?phase_label:e->section==0?global[i]:e->section==1?layer[i]:ends[i]);thermal_paint_color(r,45,56,71,255);thermal_paint_fill(r,&box);
   thermal_paint_clip(r,&box);int offset=0;if(u->field==(int)i){char prefix[192];size_t count=u->edit.cursor<191?u->edit.cursor:191;memcpy(prefix,u->edit.text,count);prefix[count]=0;int w,h;thermal_paint_measure(r,prefix,&w,&h);offset=w>box.w-12?w-box.w+12:0;thermal_paint_color(r,89,183,247,255);thermal_paint_line(r,box.x+4+w-offset,box.y+3,box.x+4+w-offset,box.y+23);}text(r,font,box.x+4-offset,box.y+5,e->values[i]);thermal_paint_clip(r,NULL);
  }
 }
 SDL_Rect footer={u->workspace.x,u->height-45,u->workspace.w,40};clipped(r,font,footer,u->height-42,e->message);
}
