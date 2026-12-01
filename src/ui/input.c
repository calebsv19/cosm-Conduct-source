#include "ui.h"
#include "inspection/report_attachment.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
void thermal_ui_layout(ThermalUi *u,int w,int h) {
    u->width=w;u->height=h;u->count=38;
    for(unsigned i=18;i<67;i++)u->controls[i]=(KitUiInteractionControl){i+1,{-100,-100,1,1},0};
    for(unsigned i=12;i<17;i++)u->controls[i]=(KitUiInteractionControl){i+1,{-100,-100,1,1},0};
    u->controls[17]=(KitUiInteractionControl){18,{20,620,260,34},1};
    for(unsigned i=0;i<3;i++)u->controls[i]=(KitUiInteractionControl){i+1,{20,90+42*(float)i,260,34},1};
    for(int i=0;i<5;i++)u->fields[i]=(SDL_Rect){140,252+42*i,140,30};
    u->controls[3]=(KitUiInteractionControl){4,{20,480,260,34},u->model.preset>=0};

    for(unsigned i=4;i<11;i++){unsigned j=i-4;u->controls[i]=(KitUiInteractionControl){i+1,{310+102*(float)(j%4),90+42*(float)(j/4),94,34},1};}
    u->controls[4].enabled=u->controls[6].enabled=u->model.state.completed_steps<u->model.plan.total_steps;
    u->controls[11]=(KitUiInteractionControl){12,{20,216,260,34},1};
    if(u->coupled_mode){
        for(unsigned i=12;i<17;i++)u->controls[i]=(KitUiInteractionControl){i+1,{20,280+44*(float)(i-12),260,34},1};
        u->controls[3].enabled=0;
        u->controls[8].bounds.width=142;u->controls[9].bounds.x=462;u->controls[9].bounds.width=142;u->controls[10].bounds.x=614;
        u->controls[4].enabled=u->controls[6].enabled=!u->coupled.replay&&!thermal_coupled_complete(&u->coupled.trace);
        u->controls[7].enabled=!u->coupled.replay;
        u->controls[8].enabled=u->controls[14].enabled=thermal_coupled_complete(&u->coupled.trace);
        u->controls[15].enabled=u->coupled.cursor>0;
        u->controls[16].enabled=u->coupled.cursor+1<u->coupled.trace.count;
    }
    if(u->assembly_mode)assembly_editor_layout(u);
    if(u->count<38)u->count=38;u->controls[37]=(KitUiInteractionControl){38,{(float)(w-230),90,210,34},1};
    if(u->heated_mode)thermal_heated_layout(u);
    thermal_shell_layout(u);
}
void thermal_ui_cancel(ThermalUi *u) {
    kit_ui_interaction_reset(&u->buttons);if(u->field>=0)kit_ui_text_cancel_composition(&u->edit);
    if(u->browser.focused)kit_ui_text_cancel_composition(&u->browser.edit);
    u->field=-1;u->browser.focused=0;SDL_StopTextInput();
}
int thermal_ui_activate(ThermalUi *u,unsigned id) {
    if(id>=117)return thermal_report_activate(u,id);
    if(id>=90)return thermal_browser_activate(u,id);
    if(id==38){thermal_ui_cancel(u);u->model.running=u->coupled.running=u->assembly.running=0;u->heated_mode=1;u->assembly_mode=u->coupled_mode=0;return 0;}
    if(id<=3||id==12||id==18){u->heated_mode=0;u->assembly.study_focus=0;}
    if(id==11){u->done=1;return 0;}
    if(u->heated_mode)return thermal_heated_activate(u,id);
    if(id==18){thermal_ui_cancel(u);u->model.running=u->coupled.running=0;u->coupled_mode=0;u->assembly_mode=1;if(!u->assembly.human_draft)assembly_editor_load(u);return 0;}
    if(u->assembly_mode&&(id==4||(id>=5&&id<=10)||id>=19))return assembly_editor_activate(u,id);
    if(id<=3||id==12){u->assembly_mode=0;u->assembly.running=0;}

    if(id==12){thermal_ui_cancel(u);u->model.running=0;if(thermal_coupled_new(&u->coupled,0,10))u->coupled_mode=1;return 0;}
    if(u->coupled_mode&&id>=5&&id!=11){
        ThermalCoupledWorkbench *s=&u->coupled;
        if(id==5&&!s->replay&&!thermal_coupled_complete(&s->trace))s->running=1;
        else if(id==6)s->running=0;
        else if(id==7){s->running=0;thermal_coupled_advance(s);}
        else if(id==8&&!s->replay)thermal_coupled_new(s,s->scenario,s->window);
        else if(id==9||id==10){s->running=0;thermal_ui_cancel(u);return (int)id;}
        else if(id==13)thermal_coupled_new(s,(s->scenario+1)%3,s->window);
        else if(id==14)thermal_coupled_new(s,s->scenario,s->window==10?5:10);
        else if(id==15)thermal_coupled_keep(s);
        else if(id==16||id==17){s->running=0;if(id==16&&s->cursor)s->cursor--;if(id==17&&s->cursor+1<s->trace.count)s->cursor++;}
        return 0;
    }
    if(id<=3){u->coupled_mode=0;thermal_coupled_close(&u->coupled);thermal_ui_cancel(u);thermal_workbench_preset(&u->model,(int)id-1);}
    else if(id==4){thermal_ui_cancel(u);thermal_workbench_apply(&u->model);}
    else if(id==5)u->model.running=1;
    else if(id==6)u->model.running=0;
    else if(id==7){u->model.running=0;thermal_workbench_step(&u->model);}
    else if(id==8)thermal_workbench_reset(&u->model);
    else if(id==9||id==10){u->model.running=0;thermal_ui_cancel(u);return (int)id;}
    else if(id==11)u->done=1;
    return 0;
}
int thermal_ui_event(ThermalUi *u,const SDL_Event *event) {
    if(u->assembly.report&&u->assembly.report->focus){
        if(event->type==SDL_KEYDOWN&&event->key.keysym.sym==SDLK_ESCAPE)return thermal_report_activate(u,118);
        if(event->type==SDL_QUIT){u->done=1;return 0;}
        KitUiInteractionEvent e;KitUiInteractionResult result;
        if(kit_ui_interaction_event_from_sdl(event,&e)&&!kit_ui_interaction_route(&u->buttons,u->controls,u->count,&e,&result).code&&result.activated_id)return thermal_report_activate(u,result.activated_id);
        return 0;
    }
    if(thermal_browser_event(u,event))return 0;
    if(event->type==SDL_QUIT){u->done=1;thermal_ui_cancel(u);return 0;}
    if(kit_ui_window_event_invalidates_sdl(event)){thermal_ui_cancel(u);return 0;}
    if(u->heated_mode&&u->study_mode&&thermal_study_event(u,event))return 0;
    if(u->assembly_mode&&assembly_editor_event(u,event))return 0;
    if(!u->assembly_mode&&!(u->heated_mode&&u->study_mode)&&u->field>=0){KitUiTextEventResult result=kit_ui_text_event_sdl(&u->edit,event);
        if(result.submit){thermal_ui_cancel(u);thermal_workbench_apply(&u->model);return 0;}
        if(result.cancel){thermal_ui_cancel(u);return 0;}
        if(result.consumed)return 0;
    }
    if(event->type==SDL_MOUSEBUTTONDOWN&&event->button.button==SDL_BUTTON_LEFT){
        SDL_Point p={event->button.x,event->button.y};
        for(int i=0;i<5;i++)if(SDL_PointInRect(&p,&u->fields[i])&&!u->assembly_mode&&!u->coupled_mode&&!u->heated_mode&&u->model.preset>=0&&(i<2||(u->model.preset>0&&i<4)||u->model.preset==2)){
            thermal_ui_cancel(u);u->field=i;kit_ui_text_bind(&u->edit,u->model.draft[i],32,KIT_UI_TEXT_SINGLE_LINE);
            kit_ui_text_command(&u->edit,KIT_UI_TEXT_SELECT_ALL,0);SDL_StartTextInput();SDL_SetTextInputRect(&u->fields[i]);return 0;
        }
        if(u->field>=0)thermal_ui_cancel(u);
    }
    KitUiInteractionEvent normalized;if(!kit_ui_interaction_event_from_sdl(event,&normalized))return 0;
    KitUiInteractionResult result;
    if(kit_ui_interaction_route(&u->buttons,u->controls,u->count,&normalized,&result).code)return 0;
    return result.activated_id?thermal_ui_activate(u,result.activated_id):0;
}

void thermal_ui_refresh_window(ThermalUi *u,SDL_Window *window){
 uint32_t changes;kit_ui_window_refresh_sdl(&u->window,window,&changes);
 if(changes)thermal_ui_cancel(u);int width,height;SDL_GetWindowSize(window,&width,&height);thermal_ui_layout(u,width,height);
 if(!u->window.presentable){u->model.running=0;u->coupled.running=0;u->assembly.running=0;}
}

void thermal_ui_tick(ThermalUi *u,double elapsed){
 if(u->assembly.report&&u->assembly.report->focus)return;
 study_poll(&u->assembly);
 if(!isfinite(elapsed)||elapsed<0)return;
 if(u->heated_mode){u->playback_credit=0;return;}
 if(!u->window.presentable){u->model.running=0;u->coupled.running=0;u->assembly.running=0;}
 if(u->assembly_mode){
  if(u->assembly.running){u->playback_credit=fmin(4,u->playback_credit+elapsed*50);if(u->playback_credit>=1){if(!assembly_advance(&u->assembly,1)){u->assembly.running=0;snprintf(u->editor.message,sizeof u->editor.message,"%.200s",u->assembly.diagnostic[0]?u->assembly.diagnostic:"Native step refused; accepted state retained.");}u->editor.sample=u->assembly.trace.count-1;u->playback_credit-=1;}}else u->playback_credit=0;
 }else if(u->coupled_mode){
  if(u->coupled.running){u->playback_credit=fmin(4,u->playback_credit+elapsed*.25*u->coupled.trace.config.rate/u->coupled.trace.config.window);if(u->playback_credit>=1){thermal_coupled_advance(&u->coupled);u->playback_credit-=1;}}
  else u->playback_credit=0;
 }else if(u->model.running){u->playback_credit=fmin(4,u->playback_credit+elapsed*120);while(u->playback_credit>=1&&u->model.running){thermal_workbench_step(&u->model);u->playback_credit-=1;}}else u->playback_credit=0;
}
