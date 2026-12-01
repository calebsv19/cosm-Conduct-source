#include "ui/ui.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void click(ThermalUi *u,unsigned id){thermal_test_click(u,id);}
static void enter(ThermalUi *u,unsigned field,const char *value){u->inspector_scroll=(int)field;thermal_ui_layout(u,u->width,u->height);SDL_Rect b=u->editor.rects[field];SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=b.x+5;e.button.y=b.y+5;thermal_ui_event(u,&e);assert(u->field==(int)field);e.type=SDL_TEXTINPUT;snprintf(e.text.text,sizeof e.text.text,"%s",value);thermal_ui_event(u,&e);e=(SDL_Event){0};e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_RETURN;thermal_ui_event(u,&e);}
static void capture(ThermalUi *u,ThermalPaint *r,TTF_Font *font,const char *out,const char *name){
 ThermalSimParticipantState before=u->assembly.state;unsigned count=u->assembly.trace.count;thermal_ui_draw(u,r,font);assert(!memcmp(&before,&u->assembly.state,sizeof before)&&u->assembly.trace.count==count);
 char path[4096];snprintf(path,sizeof path,"%s/%s.bmp",out,name);assert(thermal_paint_capture(r,path));
}
void thermal_assembly_ui_test(ThermalUi *u,SDL_Window *window,ThermalPaint *r,TTF_Font *font,const char *out){
 unsigned checks=0;thermal_ui_refresh_window(u,window);click(u,18);assert(u->assembly_mode);capture(u,r,font,out,"assembly-setup");checks++;
 ThermalSimParticipantState before=u->assembly.state;click(u,19);assert(u->assembly.human_draft&&!memcmp(&before,&u->assembly.state,sizeof before));checks++;
 cJSON *request=assembly_request(&u->assembly,"reset",NULL);char *encoded=cJSON_PrintUnformatted(request),*reply=assembly_message(&u->assembly,encoded,strlen(encoded));assert(reply&&strstr(reply,"human_draft_pending"));free(reply);free(encoded);cJSON_Delete(request);checks++;
 click(u,25);assert(!u->assembly.human_draft&&u->assembly.trace.scenario.layers==1);click(u,24);assert(u->editor.section==1);capture(u,r,font,out,"assembly-layer");checks++;
 enter(u,11,"7");assert(u->assembly.trace.scenario.layer[0].power_w==7);before=u->assembly.state;uint64_t revision=u->assembly.revision;enter(u,11,"nan");assert(u->assembly.human_draft&&u->assembly.revision==revision+1&&!memcmp(&before,&u->assembly.state,sizeof before));click(u,33);assert(!u->assembly.human_draft);checks++;
 click(u,7);assert(u->assembly.trace.count==2);char path[4096];snprintf(path,sizeof path,"%s/assembly-checkpoint",out);assert(assembly_editor_file(u,9,path));snprintf(path,sizeof path,"%s/assembly-scenario.json",out);assert(assembly_editor_file(u,29,path));checks++;
 click(u,5);assert(u->assembly.running);unsigned frames=0;while(!assembly_complete(&u->assembly.trace)){unsigned count=u->assembly.trace.count;thermal_ui_tick(u,frames%3==0?.2:frames%3==1?.017:0);assert(u->assembly.trace.count<=count+1&&++frames<10000);}assert(fabs(assembly_mean(&u->assembly.trace,600,0)-342)<1e-8);checks++;
 click(u,26);assert(assembly_complete(&u->assembly.reference));enter(u,11,"5");assert(u->assembly.trace.count==1);click(u,5);while(!assembly_complete(&u->assembly.trace))thermal_ui_tick(u,.2);cJSON *comparison=assembly_comparison(&u->assembly.trace,&u->assembly.reference);assert(comparison);assert(fabs(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(comparison,"layer_max_delta_k"),0)->valuedouble-12)<1e-8);cJSON_Delete(comparison);checks++;
 click(u,24);assert(u->editor.section==2);capture(u,r,font,out,"assembly-boundaries");click(u,24);assert(u->editor.section==3);capture(u,r,font,out,"assembly-comparison");checks++;
 snprintf(path,sizeof path,"%s/assembly-result.json",out);assert(assembly_editor_file(u,27,path));assert(!assembly_editor_file(u,27,path));checks++;
 assert(assembly_editor_file(u,28,path)&&u->assembly.replay);unsigned count=u->assembly.trace.count;click(u,5);click(u,7);assert(!u->assembly.running&&u->assembly.trace.count==count);capture(u,r,font,out,"assembly-replay");checks++;
 snprintf(path,sizeof path,"%s/assembly-checkpoint",out);assert(assembly_editor_file(u,10,path)&&!u->assembly.replay&&u->assembly.trace.count==2);click(u,5);SDL_HideWindow(window);SDL_Delay(30);thermal_ui_refresh_window(u,window);assert(!u->assembly.running);SDL_ShowWindow(window);SDL_Delay(30);thermal_ui_refresh_window(u,window);checks++;
 SDL_SetWindowSize(window,1000,680);SDL_Delay(30);thermal_ui_refresh_window(u,window);capture(u,r,font,out,"assembly-minimum");checks++;
 click(u,33);click(u,19);click(u,25);click(u,19);click(u,25);assert(u->assembly.trace.scenario.cycle);click(u,24);assert(u->editor.section==4);capture(u,r,font,out,"cycle-editor");checks++;
 enter(u,1,"12");assert(u->assembly.trace.scenario.phase[0].power_w[0]==12);before=u->assembly.state;enter(u,0,"0");assert(u->assembly.human_draft&&!memcmp(&before,&u->assembly.state,sizeof before));click(u,33);checks++;
 click(u,36);assert(u->editor.draft.phases==4&&u->assembly.human_draft);click(u,25);assert(u->assembly.trace.scenario.phases==4);click(u,37);click(u,25);assert(u->assembly.trace.scenario.phases==3);click(u,35);assert(u->editor.phase==1);click(u,34);assert(u->editor.phase==0);checks++;
 click(u,24);assert(u->editor.section==0);enter(u,4,"300");assert(u->assembly.trace.scenario.steps==300&&u->assembly.trace.scenario.phase[0].end_step==100);enter(u,4,"600");checks++;
 click(u,5);while(u->assembly.trace.count<=200)thermal_ui_tick(u,.2);click(u,6);snprintf(path,sizeof path,"%s/cycle-checkpoint",out);assert(assembly_editor_file(u,9,path));checks++;
 click(u,5);while(!assembly_complete(&u->assembly.trace))thermal_ui_tick(u,.2);assert(fabs(u->assembly.state.source_j-30000)<1e-8&&assembly_mean(&u->assembly.trace,400,0)>assembly_mean(&u->assembly.trace,600,0));snprintf(path,sizeof path,"%s/cycle-result.json",out);assert(assembly_editor_file(u,27,path));click(u,24);click(u,24);click(u,24);assert(u->editor.section==3);capture(u,r,font,out,"cycle-results");checks++;
 assert(assembly_editor_file(u,28,path)&&u->assembly.replay);snprintf(path,sizeof path,"%s/cycle-checkpoint",out);assert(assembly_editor_file(u,10,path)&&u->assembly.trace.count==201&&!u->assembly.replay);checks++;
 click(u,33);click(u,1);assert(!u->assembly_mode&&u->model.preset==0);checks++;
 printf("PASS TS8+TS9 UI: %u editor/dispatcher/draft-lock/cadence/conservation/compare/checkpoint/replay/lifecycle checks\n",checks);
}
