#include "ui.h"
#include "kit_graph_timeseries.h"
#include "kit_viz.h"
#include <math.h>
#include <stdio.h>
static void text(ThermalPaint *r,TTF_Font *f,int x,int y,const char *s){(void)f;thermal_paint_text(r,x,y,s,(KitRenderColor){225,231,239,255});}
static void reference(double t,int cold,float *g,float *a,float *b){double x=cold?0:50,y=cold?50:0,z=cold?30:20,m=(x+y+z)/3,u=(x-z)/2,v=(x+z-2*y)/6;*g=(float)(300+m+u*exp(-t)+v*exp(-3*t));*a=(float)(300+m-2*v*exp(-3*t));*b=(float)(300+m-u*exp(-t)+v*exp(-3*t));}
void thermal_ui_coupled_draw(ThermalUi *u,ThermalPaint *r,TTF_Font *font){
 ThermalCoupledWorkbench *w=&u->coupled;const ThermalCoupledTrace *t=&w->trace;if(!t->count)return;
 const ThermalCoupledSample *s=&t->samples[w->cursor];char label[256];
 const char *name[]={"Gas heats solid","Solid heats gas","Zero interface transfer","Affine gas (replay)","Diffusive gas (replay)"};
 text(r,font,u->workspace.x,76,name[t->config.scenario]);
 snprintf(label,sizeof label,"%s  |  time %llu/%u s  |  sample %u/%u",w->replay?"READ-ONLY REPLAY":w->running?"RUNNING":"PAUSED",(unsigned long long)s->tick,t->config.rate,w->cursor+1,t->count);text(r,font,u->workspace.x,104,label);
 text(r,font,u->inspector.x,344,"Authored Robin exchange law");text(r,font,u->inspector.x,370,"h = 16 W/(m2 K); zero: h = 0");snprintf(label,sizeof label,"%u cubed gas; two solid cells",t->config.grid);text(r,font,u->inspector.x,396,label);
 snprintf(label,sizeof label,"Window %.4g ms | native dt %.4g ms",1000.*t->config.window/t->config.rate,1000./t->config.rate);text(r,font,u->inspector.x,422,label);
 text(r,font,u->workspace.x,180,"Fixed-support schematic; colors 300-360 K; not resolved wall convection");
 float values[3];for(int i=0;i<3;i++)values[i]=(float)s->temperature_k[i];uint8_t rgba[12];kit_viz_build_heatmap_rgba(values,3,1,300,360,KIT_VIZ_COLORMAP_HEAT,rgba,sizeof rgba);
 int width=(u->workspace.w-20)/3;const char *labels[]={"Gas support","Solid cell 0","Solid cell 1"};
 for(int i=0;i<3;i++){SDL_Rect box={u->workspace.x+i*(width+10),215,width,60};thermal_paint_color(r,rgba[4*i],rgba[4*i+1],rgba[4*i+2],255);thermal_paint_fill(r,&box);text(r,font,box.x+5,220,labels[i]);snprintf(label,sizeof label,"%.5f K",s->temperature_k[i]);text(r,font,box.x+5,249,label);}
 snprintf(label,sizeof label,"Interface: %s   Q = %.7g J   window-average power = %.6g W",s->power_w>0?"gas -> solid":s->power_w<0?"solid -> gas":"zero",s->q_j,s->power_w);text(r,font,u->workspace.x,300,label);
 snprintf(label,sizeof label,"Gas change %.7g J  |  Solid change %.7g J",s->gas_change_j,s->solid_change_j);text(r,font,u->workspace.x,328,label);
 snprintf(label,sizeof label,"Joint closure %.3g J  |  Mapping %.3g J  |  Time allocation %.3g J",s->gas_change_j+s->solid_change_j,s->mapping_residual_j,s->time_residual_j);text(r,font,u->workspace.x,353,label);
 int compare=thermal_coupled_comparable(t,&w->reference);
 if(compare)snprintf(label,sizeof label,"Reference %.4g ms | max common-time difference %.7g K",1000.*w->reference.config.window/t->config.rate,thermal_coupled_difference(t,&w->reference));
 else snprintf(label,sizeof label,"Complete run -> Keep reference -> change window -> Run to compare.");text(r,font,u->workspace.x,381,label);
 text(r,font,u->workspace.x,410,"Gas: cyan | Solid 0: orange | Solid 1: green | reference: darker colors");
 text(r,font,u->workspace.x,433,t->config.scenario<2?"Thin pale curves: independent three-capacity analytical reference":t->config.scenario==2?"Zero interface: gas unchanged; internal solid conduction remains active":"Native TS5 replay; this profile has no three-capacity analytical curve");
 float times[3][THERMAL_COUPLED_SAMPLES],temperatures[9][THERMAL_COUPLED_SAMPLES];
 KitGraphTsSeries series[9];unsigned nseries=0;
 KitRenderColor colors[3]={{89,183,247,255},{247,168,89,255},{110,220,140,255}};
 for(int which=0;which<2;which++){
  const ThermalCoupledTrace *trace=which?&w->reference:t;
  if(!trace->count||trace->config.scenario!=t->config.scenario||trace->config.rate!=t->config.rate||trace->config.grid!=t->config.grid)continue;
  for(unsigned j=0;j<trace->count;j++){times[which][j]=(float)((double)trace->samples[j].tick/trace->config.rate);for(int k=0;k<3;k++)temperatures[3*which+k][j]=(float)trace->samples[j].temperature_k[k];}
  for(int k=0;k<3;k++){KitRenderColor c=colors[k];if(which){c.r/=2;c.g/=2;c.b/=2;}series[nseries++]=(KitGraphTsSeries){times[which],temperatures[3*which+k],trace->count,labels[k],c};}
 }
 if(t->config.scenario<2){for(unsigned j=0;j<101;j++){times[2][j]=j/100.f;reference(j/100.,t->config.scenario==1,&temperatures[6][j],&temperatures[7][j],&temperatures[8][j]);}for(int k=0;k<3;k++)series[nseries++]=(KitGraphTsSeries){times[2],temperatures[6+k],101,"Analytical",{170,175,185,255}};}
 KitRenderCommand commands[4096];KitRenderCommandBuffer buffer={commands,4096,0};KitRenderFrame frame={(unsigned)u->width,(unsigned)u->height,&buffer};
 KitGraphTsSeries ordered[9];unsigned position=0;
 if(t->config.scenario<2)for(unsigned i=nseries-3;i<nseries;i++)ordered[position++]=series[i];
 for(unsigned i=3;i<nseries-(t->config.scenario<2?3:0);i++)ordered[position++]=series[i];
 for(unsigned i=0;i<3;i++)ordered[position++]=series[i];
 KitGraphTsView view={0,1,300,360};KitGraphTsStyle style;kit_graph_ts_style_default(&style);style.show_legend=style.show_hover_label=0;style.max_render_points=256;
 KitRenderRect plot={u->workspace.x,460,(float)(u->workspace.w),(float)(u->height-550)};kit_graph_ts_draw_plot(&frame,plot,ordered,nseries,&view,&style);thermal_ui_paint_frame(r,&frame);
 text(r,font,u->workspace.x+5,466,"360 K");text(r,font,u->workspace.x+5,u->height-115,"300 K");text(r,font,u->workspace.x+20,u->height-80,"0 s");text(r,font,u->workspace.x+u->workspace.w-55,u->height-80,"1 s");
 SDL_Rect clip={u->workspace.x,u->height-45,u->workspace.w,40};thermal_paint_clip(r,&clip);text(r,font,u->workspace.x,u->height-42,w->message);thermal_paint_clip(r,NULL);
}
