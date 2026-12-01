#include "ui/ui.h"
#include "app/cfd_memory.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void click(ThermalUi *u,unsigned id){thermal_test_click(u,id);}
static void capture(ThermalUi *u,ThermalPaint *r,TTF_Font *f,const char *out,const char *name){
 ThermalCoupledTrace *before=malloc(sizeof(*before));assert(before);*before=u->coupled.trace;thermal_ui_draw(u,r,f);assert(!memcmp(before,&u->coupled.trace,sizeof(*before)));free(before);
 char path[4096];snprintf(path,sizeof path,"%s/%s.bmp",out,name);assert(thermal_paint_capture(r,path));
}
void thermal_coupled_ui_test(ThermalUi *u,SDL_Window *window,ThermalPaint *r,TTF_Font *f,const char *out){
 unsigned checks=0;click(u,12);assert(u->coupled_mode&&u->coupled.trace.count==1);checks++;
 char partial[4096];snprintf(partial,sizeof partial,"%s/refused-partial",out);assert(!thermal_coupled_export(partial,&u->coupled.trace,NULL));
 click(u,7);assert(u->coupled.trace.count==2);checks++;
 click(u,5);assert(u->coupled.running);click(u,6);assert(!u->coupled.running);checks++;
 /* Allocation refusal after setup: no accepted trace/sample adoption. */
 ThermalCoupledTrace *before=malloc(sizeof(*before));assert(before);*before=u->coupled.trace;
 CfdMemoryBudget limited={.limit_bytes=1};CfdMemoryBudget *prior=cfd_memory_scope(&limited);
 assert(!thermal_coupled_advance(&u->coupled));cfd_memory_scope(prior);assert(!limited.live_bytes&&!memcmp(before,&u->coupled.trace,sizeof(*before)));free(before);checks++;
 Uint64 max_step=0;
 click(u,5);unsigned frames=0;
 while(!thermal_coupled_complete(&u->coupled.trace)){unsigned count=u->coupled.trace.count;Uint64 start=SDL_GetPerformanceCounter();thermal_ui_tick(u,frames%3==0?0:frames%3==1?.017:.22);Uint64 elapsed=SDL_GetPerformanceCounter()-start;if(elapsed>max_step)max_step=elapsed;assert(u->coupled.trace.count<=count+1&&++frames<10000);}
 assert(!u->coupled.running);checks++;
 assert(thermal_coupled_trace_valid(&u->coupled.trace));capture(u,r,f,out,"coupled-hot");checks++;
 click(u,15);assert(u->coupled.reference.count==41);click(u,14);assert(u->coupled.window==5&&u->coupled.reference.count==41&&u->coupled.trace.count==1);checks++;
 while(!thermal_coupled_complete(&u->coupled.trace))assert(thermal_coupled_advance(&u->coupled));
 double delta=thermal_coupled_difference(&u->coupled.trace,&u->coupled.reference);assert(delta>.014&&delta<.0141);capture(u,r,f,out,"coupled-comparison");checks++;
 unsigned cursor=u->coupled.cursor;click(u,16);assert(u->coupled.cursor==cursor-1);click(u,17);assert(u->coupled.cursor==cursor);checks++;
 char path[4096];snprintf(path,sizeof path,"%s/coupled-result",out);
 assert(thermal_coupled_export(path,&u->coupled.trace,&u->coupled.reference));assert(!thermal_coupled_export(path,&u->coupled.trace,NULL));checks++;
 before=malloc(2*sizeof(*before));assert(before);before[0]=u->coupled.trace;before[1]=u->coupled.reference;
 assert(!thermal_coupled_load(&u->coupled,"/nonexistent-ts7-result"));assert(!memcmp(before,&u->coupled.trace,sizeof(*before)));
 assert(thermal_coupled_load(&u->coupled,path));assert(!memcmp(before,&u->coupled.trace,sizeof(*before))&&!memcmp(before+1,&u->coupled.reference,sizeof(*before)));free(before);
 assert(u->coupled.replay&&!u->coupled.runner&&u->coupled.cursor==0);click(u,5);click(u,7);assert(!u->coupled.running&&u->coupled.cursor==0);capture(u,r,f,out,"coupled-replay");checks++;
 click(u,13);assert(!u->coupled.replay&&u->coupled.scenario==1&&u->coupled.reference.count==0);
 while(!thermal_coupled_complete(&u->coupled.trace))assert(thermal_coupled_advance(&u->coupled));assert(u->coupled.trace.samples[u->coupled.cursor].q_j<0);capture(u,r,f,out,"coupled-cold");checks++;
 click(u,13);assert(u->coupled.scenario==2);while(!thermal_coupled_complete(&u->coupled.trace))assert(thermal_coupled_advance(&u->coupled));assert(u->coupled.trace.samples[u->coupled.cursor].q_j==0);capture(u,r,f,out,"coupled-zero");checks++;
 click(u,8);assert(u->coupled.trace.count==1);click(u,5);SDL_HideWindow(window);SDL_Delay(30);thermal_ui_refresh_window(u,window);assert(!u->window.presentable&&!u->coupled.running);SDL_ShowWindow(window);SDL_Delay(30);checks++;
 SDL_SetWindowSize(window,1000,680);SDL_Delay(30);thermal_ui_layout(u,1000,680);capture(u,r,f,out,"coupled-minimum-size");checks++;
 /* Largest admitted observation history, two traces: bounded plotting only. */
 ThermalCoupledRunner *long_run=thermal_coupled_create((ThermalCoupledConfig){8,800,1,0});assert(long_run);
 while(!thermal_coupled_complete(thermal_coupled_trace(long_run)))assert(thermal_coupled_step(long_run));
 thermal_coupled_close(&u->coupled);u->coupled.trace=*thermal_coupled_trace(long_run);u->coupled.reference=u->coupled.trace;u->coupled.cursor=800;u->coupled.replay=1;thermal_coupled_destroy(long_run);
 capture(u,r,f,out,"coupled-long-replay");assert(thermal_coupled_trace_valid(&u->coupled.trace));checks++;
 click(u,1);assert(!u->coupled_mode&&!u->coupled.runner&&u->model.preset==0);checks++;
 printf("PASS coupled UI: %u routing/parity/compare/refusal/export/replay/lifecycle checks; max measured window %.3f ms\n",checks,1000.*max_step/SDL_GetPerformanceFrequency());
}
