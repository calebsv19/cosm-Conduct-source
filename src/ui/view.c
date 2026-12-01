#include "ui.h"
#include "inspection/report_attachment.h"
#include "kit_ui_sdl.h"
#include "kit_graph_timeseries.h"
#include "kit_viz.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
static const KitRenderColor text_color={225,231,239,255};
static void text(ThermalPaint *r,TTF_Font *font,int x,int y,const char *s,KitRenderColor c){(void)font;thermal_paint_text(r,x,y,s,c);}
static void clipped(TTF_Font *font,ThermalPaint *r,const SDL_Rect *clip,int x,int y,const char *s,int scale,KitRenderColor c){(void)scale;SDL_Rect old=r->clip;int active=r->clipped;thermal_paint_clip(r,clip);text(r,font,x,y,s,c);thermal_paint_clip(r,active?&old:NULL);}
static void color(ThermalPaint *r,KitRenderColor c){thermal_paint_color(r,c.r,c.g,c.b,c.a);}
void thermal_ui_paint_frame(ThermalPaint *r,KitRenderFrame *f){thermal_paint_graph(r,f);}
void thermal_ui_draw(ThermalUi *u,ThermalPaint *r,TTF_Font *font) {
    thermal_paint_size(r,u->width,u->height);
    color(r,(KitRenderColor){20,26,36,255});thermal_paint_clear(r);
    r->split_x=u->inspector.x-12;thermal_shell_draw(u,r);

    if(u->assembly.report&&u->assembly.report->focus){thermal_report_draw(u,r);return;}
    if(u->heated_mode){thermal_heated_draw(u,r,font);return;}
    if(u->assembly_mode){assembly_editor_draw(u,r,font);return;}
    if(u->coupled_mode){thermal_ui_coupled_draw(u,r,font);return;}
    const char *fields[]={"Initial K","Total power W","Hot end K","Cold end K","R m2 K/W"};
    for(int i=0;i<5;i++){if(u->fields[i].x<0)continue;SDL_Rect box=u->fields[i];text(r,font,box.x,box.y-21,fields[i],text_color);color(r,(KitRenderColor){45,56,71,255});thermal_paint_fill(r,&box);thermal_paint_clip(r,&box);text(r,font,box.x+5,box.y+4,u->model.draft[i],text_color);if(u->field==i){color(r,(KitRenderColor){89,183,247,255});thermal_paint_outline(r,&box);int width=0,height=0;char prefix[32];size_t n=u->edit.cursor<31?u->edit.cursor:31;memcpy(prefix,u->edit.text,n);prefix[n]=0;thermal_paint_measure(r,prefix,&width,&height);thermal_paint_line(r,box.x+5+width,box.y+4,box.x+5+width,box.y+25);}thermal_paint_clip(r,NULL);}
    text(r,font,u->workspace.x,76,thermal_workbench_name(u->model.preset),text_color);
    char label[256];CoreSimTimeRatio time;core_sim_time_point_to_seconds(u->model.state.time,&time);
    snprintf(label,sizeof label,"Model time %llu/%llu s   Step %llu/%llu   %s",(unsigned long long)time.numerator,(unsigned long long)time.denominator,(unsigned long long)u->model.state.completed_steps,(unsigned long long)u->model.plan.total_steps,u->model.running?"RUNNING":"PAUSED");text(r,font,u->workspace.x,104,label,text_color);
    double t[CORE_THERMAL_ROD_MAX_CELLS];thermal_sim_participant_observe(&u->model.plan,&u->model.state,t);
    float values[THERMAL_GUI_CELLS];unsigned count=u->model.plan.model.count;double length=0;for(unsigned i=0;i<count;i++){values[i]=(float)t[i];length+=u->model.plan.model.width_m[i];}
    uint8_t rgba[THERMAL_GUI_CELLS*4];kit_viz_build_heatmap_rgba(values,count,1,250,450,KIT_VIZ_COLORMAP_HEAT,rgba,sizeof rgba);
    int view_width=u->workspace.w;double x=u->workspace.x;
    for(unsigned i=0;i<count;i++){double width=view_width*u->model.plan.model.width_m[i]/length;SDL_Rect rect={(int)x,210,(int)ceil(width),65};color(r,(KitRenderColor){rgba[4*i],rgba[4*i+1],rgba[4*i+2],255});thermal_paint_fill(r,&rect);color(r,(KitRenderColor){10,15,22,255});thermal_paint_outline(r,&rect);if(count<=8){snprintf(label,sizeof label,"%.2f K",t[i]);text(r,font,(int)x+4,286,label,text_color);}x+=width;}
    snprintf(label,sizeof label,"Physical length %.3g m   Fixed heat scale: 250 K to 450 K   Cell-center temperatures",length);text(r,font,u->workspace.x,180,label,text_color);
    snprintf(label,sizeof label,"Source %.6g J  Sink %.6g J  Boundaries %.6g J",u->model.state.source_j,u->model.state.sink_j,u->model.state.faces_j[0]-u->model.state.faces_j[count]);text(r,font,u->workspace.x,330,label,text_color);
    CoreThermalRodState initial;core_thermal_material_rod_init(&u->model.plan.model,u->model.plan.initial_k,&initial);double stored_change=0;for(unsigned i=0;i<count;i++)stored_change+=u->model.state.native.energy_j[i]-initial.energy_j[i];
    snprintf(label,sizeof label,"Stored change %.6g J  |  residual %.3g J  |  dt %.6g s",stored_change,thermal_workbench_balance(&u->model),(double)u->model.plan.step_seconds.numerator/u->model.plan.step_seconds.denominator);text(r,font,u->workspace.x,356,label,text_color);
    if(count==2&&u->model.plan.model.contact[1].resistance_m2_k_per_w>0){double g;CoreThermalProperties a,b;core_thermal_material_evaluate(&u->model.plan.model.material[0],t[0],&a);core_thermal_material_evaluate(&u->model.plan.model.material[1],t[1],&b);core_thermal_contact_conductance(u->model.plan.model.area_m2,.5*u->model.plan.model.width_m[0]/a.conductivity_w_per_m_k,.5*u->model.plan.model.width_m[1]/b.conductivity_w_per_m_k,&u->model.plan.model.contact[1],&g);double flow=g*(t[0]-t[1]);snprintf(label,sizeof label,"Interface flow %.4g W; contact temperature jump %.4g K",flow,flow*u->model.plan.model.contact[1].resistance_m2_k_per_w/u->model.plan.model.area_m2);text(r,font,u->workspace.x,380,label,text_color);}
    KitRenderCommand commands[4096];KitRenderCommandBuffer buffer={commands,4096,0};KitRenderFrame frame={(unsigned)u->width,(unsigned)u->height,&buffer};
    KitGraphTsSeries series[2]={{u->model.history_t,u->model.history_first,u->model.history_count,"First cell",{89,183,247,255}},{u->model.history_t,u->model.history_last,u->model.history_count,"Last cell",{247,168,89,255}}};
    KitGraphTsView view={0,(float)((double)u->model.plan.total_steps*u->model.plan.step_seconds.numerator/u->model.plan.step_seconds.denominator),250,450};
    KitGraphTsStyle style;kit_graph_ts_style_default(&style);style.show_legend=0;style.show_hover_label=0;
    KitRenderRect plot={u->workspace.x,430,(float)view_width,(float)(u->height-510)};kit_graph_ts_draw_plot(&frame,plot,series,count>1?2:1,&view,&style);thermal_ui_paint_frame(r,&frame);
    text(r,font,u->workspace.x+5,440,"450 K",text_color);text(r,font,u->workspace.x+5,u->height-110,"250 K",text_color);text(r,font,u->workspace.x+10,u->height-80,"0 s",text_color);snprintf(label,sizeof label,"%.6g s",view.x_max);text(r,font,u->workspace.x+u->workspace.w-70,u->height-80,label,text_color);
    text(r,font,u->workspace.x,408,"Temperature K vs exact model time s   Blue: first cell   Orange: last cell",text_color);
    SDL_Rect footer={u->workspace.x,u->height-45,u->workspace.w,40};clipped(font,r,&footer,u->workspace.x,u->height-42,u->model.message,1,text_color);
}
