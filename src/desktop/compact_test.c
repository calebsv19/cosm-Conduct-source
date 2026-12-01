#include "ui/ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void press(ThermalUi *u,unsigned id){thermal_ui_layout(u,u->width,u->height);KitRenderRect b=u->controls[id-1].bounds;assert(b.x>=0);SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=(int)(b.x+b.width/2);e.button.y=(int)(b.y+b.height/2);thermal_ui_event(u,&e);e.type=SDL_MOUSEBUTTONUP;thermal_ui_event(u,&e);thermal_ui_layout(u,u->width,u->height);}
void thermal_test_click(ThermalUi *u,unsigned id){int preset=id<=3?(int)id-1:id==18?3:id==12?9:id==38?12:-1;if(preset>=0){u->browser.query[0]=0;u->browser.scroll=preset;thermal_ui_layout(u,u->width,u->height);press(u,100+(unsigned)preset);press(u,90);}else press(u,id);}
static void geometry(ThermalUi *u){thermal_ui_layout(u,u->width,u->height);for(unsigned i=0;i<u->count;i++){KitRenderRect a=u->controls[i].bounds;if(a.x<0){assert(!u->controls[i].enabled);continue;}assert(a.x+a.width<=u->width&&a.y+a.height<=u->height);for(unsigned j=i+1;j<u->count;j++){KitRenderRect b=u->controls[j].bounds;if(b.x<0)continue;assert(!(a.x<b.x+b.width&&b.x<a.x+a.width&&a.y<b.y+b.height&&b.y<a.y+a.height));}}}
void thermal_compact_ui_test(ThermalUi *u,SDL_Window *w,ThermalPaint *r,TTF_Font *f,const char *out){
 unsigned checks=0;thermal_test_click(u,1);thermal_test_click(u,7);ThermalSimParticipantState before=u->model.state;
 press(u,101);assert(u->model.preset==0&&!memcmp(&before,&u->model.state,sizeof before));checks++;
 SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=20;e.button.y=92;thermal_ui_event(u,&e);e.type=SDL_TEXTINPUT;strcpy(e.text.text,"Contact");thermal_ui_event(u,&e);assert(!strcmp(u->browser.query,"Contact")&&!memcmp(&before,&u->model.state,sizeof before));checks++;
 e=(SDL_Event){0};e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_DOWN;thermal_ui_event(u,&e);assert(!memcmp(&before,&u->model.state,sizeof before));checks++;
 e.key.keysym.sym=SDLK_ESCAPE;thermal_ui_event(u,&e);assert(!u->browser.focused);checks++;
 strcpy(u->model.draft[0],"bad");u->browser.selected=1;thermal_ui_activate(u,90);assert(u->model.preset==0&&!memcmp(&before,&u->model.state,sizeof before));thermal_basic_revert(u);assert(!thermal_basic_pending(u)&&!memcmp(&before,&u->model.state,sizeof before));checks++;
 u->assembly.study_busy=1;thermal_ui_activate(u,90);assert(u->model.preset==0);u->assembly.study_busy=0;checks++;
 for(int width=1000;width<=1400;width+=400){SDL_SetWindowSize(w,width,740);SDL_Delay(30);thermal_ui_refresh_window(u,w);geometry(u);thermal_ui_draw(u,r,f);char path[4096];snprintf(path,sizeof path,"%s/compact-shell-%d.bmp",out,width);assert(thermal_paint_capture(r,path));checks++;}
 for(int width=1000;width<=1400;width+=400){SDL_SetWindowSize(w,width,680);SDL_Delay(30);thermal_ui_refresh_window(u,w);for(unsigned preset=0;preset<16;preset++){u->browser.query[0]=0;u->browser.scroll=(int)preset;thermal_ui_layout(u,width,680);press(u,100+preset);press(u,90);assert(!u->assembly.human_draft);geometry(u);checks++;}}
 u->browser.query[0]=0;u->browser.scroll=13;thermal_ui_layout(u,u->width,u->height);press(u,113);press(u,90);thermal_test_click(u,1);printf("PASS compact UI: %u browse/search/draft/worker/geometry/native drawing checks\n",checks);
}
