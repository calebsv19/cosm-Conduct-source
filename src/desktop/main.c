#include "ui/ui.h"
#include "inspection/report_attachment.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include <unistd.h>
#include <SDL2/SDL_vulkan.h>
void thermal_activate(void);
static void drain(ThermalUi *u,SDL_Window *window) {
    SDL_Event e;while(SDL_PollEvent(&e)){
        if(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_F11){thermal_ui_cancel(u);kit_ui_window_fullscreen_key_sdl(window,&e);continue;}
        int intent=thermal_ui_event(u,&e);if(intent){char path[4096];int kind=intent==119?15:intent==125?16:u->heated_mode?(u->study_mode?(intent==52||intent==59?11:intent==54||intent==67||intent==74?12:intent==60||intent==68?13:14):10):u->assembly_mode?(intent==9?8:intent==10?9:intent==27?6:intent==28?7:intent==29?4:5):u->coupled_mode?(intent==9?2:3):intent==9;
            if(thermal_choose_path(kind,path,sizeof path)){
                if(intent==119||intent==125)thermal_report_file(u,(unsigned)intent,path);
                else if(u->heated_mode){if(u->study_mode)thermal_study_file(u,(unsigned)intent,path);else thermal_heated_file(u,path);}
                else if(u->assembly_mode)assembly_editor_file(u,(unsigned)intent,path);
                else if(u->coupled_mode){int failed=intent==9?!thermal_coupled_export(path,&u->coupled.trace,thermal_coupled_comparable(&u->coupled.trace,&u->coupled.reference)?&u->coupled.reference:NULL):!thermal_coupled_load(&u->coupled,path);snprintf(u->coupled.message,sizeof u->coupled.message,"%s",failed?"Result operation refused: observations retained.":intent==9?"Completed observations exported; no restart state.":"READ-ONLY REPLAY: no coupled checkpoint or resume.");}
                else {int failed=intent==9?thermal_workbench_save(&u->model,path):thermal_workbench_open(&u->model,path);snprintf(u->model.message,sizeof u->model.message,"%s",failed?"Storage operation refused; accepted experiment retained.":"Native checkpoint operation accepted.");}
            }if(intent!=119&&intent!=125)thermal_ui_cancel(u);
        }
    }
    thermal_ui_refresh_window(u,window);
}
static void screenshot(ThermalPaint *renderer,const char *root,const char *name) {
    char path[4096];snprintf(path,sizeof path,"%s/%s.bmp",root,name);assert(thermal_paint_capture(renderer,path));
}
static void click(ThermalUi *u,unsigned id){thermal_test_click(u,id);}
static void self_test(ThermalUi *u,SDL_Window *w,ThermalPaint *r,TTF_Font *font,const char *output) {
    unsigned tests=0;
    for(int preset=0;preset<3;preset++){
        click(u,preset+1);assert(u->model.preset==preset&&u->model.state.completed_steps==0);tests++;
        click(u,7);assert(u->model.state.completed_steps==1);tests++;
        click(u,5);assert(u->model.running);click(u,6);assert(!u->model.running);tests++;
        for(int i=1;i<600;i++)assert(!thermal_workbench_step(&u->model));
        ThermalSimParticipantState before=u->model.state;thermal_ui_draw(u,r,font);assert(!memcmp(&before,&u->model.state,sizeof before));tests++;
        char name[40];snprintf(name,sizeof name,"preset%d-final",preset);screenshot(r,output,name);thermal_paint_present(r);
        click(u,8);assert(u->model.state.completed_steps==0);tests++;
    }
    /* Production routing: press origin, lifecycle cancellation, text ownership. */
    SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=(int)u->controls[4].bounds.x+5;e.button.y=(int)u->controls[4].bounds.y+5;thermal_ui_event(u,&e);
    e.type=SDL_WINDOWEVENT;e.window.event=SDL_WINDOWEVENT_FOCUS_LOST;thermal_ui_event(u,&e);
    e.type=SDL_MOUSEBUTTONUP;e.button.button=SDL_BUTTON_LEFT;e.button.x=(int)u->controls[4].bounds.x+5;e.button.y=(int)u->controls[4].bounds.y+5;thermal_ui_event(u,&e);assert(!u->model.running&&!u->buttons.captured_id);tests++;
    ThermalSimParticipantState before=u->model.state;
    e.type=SDL_MOUSEBUTTONDOWN;e.button.x=u->fields[0].x+5;e.button.y=u->fields[0].y+5;thermal_ui_event(u,&e);assert(u->field==0);
    e.type=SDL_TEXTINPUT;strcpy(e.text.text,"invalid");thermal_ui_event(u,&e);
    e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_RETURN;thermal_ui_event(u,&e);assert(!memcmp(&before,&u->model.state,sizeof before));tests++;
    thermal_basic_revert(u);click(u,1);thermal_ui_draw(u,r,font);screenshot(r,output,"first-frame");thermal_paint_present(r);
    SDL_SetWindowSize(w,1200,800);SDL_Delay(50);drain(u,w);assert(u->width==1200);thermal_ui_draw(u,r,font);screenshot(r,output,"resized");thermal_paint_present(r);tests++;
    SDL_HideWindow(w);SDL_Delay(30);drain(u,w);assert(!u->window.presentable);tests++;
    SDL_ShowWindow(w);SDL_Delay(30);drain(u,w);assert(u->window.presentable);tests++;
    SDL_MinimizeWindow(w);for(int wait=0;wait<100;wait++){SDL_Delay(20);drain(u,w);if(!u->window.presentable)break;}assert(!u->window.presentable);SDL_RestoreWindow(w);for(int wait=0;wait<100;wait++){SDL_Delay(20);drain(u,w);if(u->window.presentable)break;}assert(u->window.presentable);tests++;
    e=(SDL_Event){0};e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_F11;assert(kit_ui_window_fullscreen_key_sdl(w,&e));for(int wait=0;wait<100;wait++){SDL_Delay(20);drain(u,w);if(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN_DESKTOP)break;}assert(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN_DESKTOP);thermal_ui_draw(u,r,font);screenshot(r,output,"fullscreen");thermal_paint_present(r);
    assert(kit_ui_window_fullscreen_key_sdl(w,&e));SDL_Delay(60);drain(u,w);assert(!(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN));tests++;
    /* Exact production drawable sizing; native1x and2x run separately. */
    int dw,dh;SDL_Vulkan_GetDrawableSize(w,&dw,&dh);assert(dw>=u->width&&dh>=u->height);tests++;
    printf("Conduct drawable: %dx%d logical %dx%d\n",dw,dh,u->width,u->height);
    thermal_ui_draw(u,r,font);screenshot(r,output,"native-scale");assert(r->valid);tests++;
    thermal_compact_ui_test(u,w,r,font,output);
    thermal_coupled_ui_test(u,w,r,font,output);
    thermal_assembly_ui_test(u,w,r,font,output);
    thermal_heated_ui_test(u,w,r,font,output);
    thermal_study_ui_test(u,w,r,font,output);
    e.type=SDL_QUIT;thermal_ui_event(u,&e);assert(u->done);tests++;
    printf("PASS UI: %u production-route/render/native-lifecycle/scale checks\n",tests);
}
int main(int argc,char **argv) {
    int test=argc==3&&!strcmp(argv[1],"--self-test");if(argc!=1&&!test){fputs("Usage: thermal_sim_gui [--self-test ARTIFACT_DIR]\n",stderr);return 2;}
    setenv("SDL_VIDEO_MAC_FULLSCREEN_SPACES","0",0);
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS)||TTF_Init()){fprintf(stderr,"SDL: %s\n",SDL_GetError());return 1;}
    SDL_Window *window=SDL_CreateWindow(getenv("THERMAL_APP_TITLE")?getenv("THERMAL_APP_TITLE"):"Conduct",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,1100,740,SDL_WINDOW_VULKAN|SDL_WINDOW_RESIZABLE|(getenv("THERMAL_LOW_DPI")?0:SDL_WINDOW_ALLOW_HIGHDPI));
    ThermalPaint *renderer=calloc(1,sizeof(*renderer));
    setenv("VK_RENDERER_SHADER_ROOT",THERMAL_RENDERER_ROOT,0);
    int paint_ready=window&&renderer&&thermal_paint_init(renderer,window,THERMAL_GUI_FONT);
    TTF_Font *font=TTF_OpenFont(getenv("THERMAL_APP_FONT")?getenv("THERMAL_APP_FONT"):THERMAL_GUI_FONT,16);
    if(!paint_ready||!font){fprintf(stderr,"UI initialization: %s\n",SDL_GetError());return 1;}
    SDL_SetWindowMinimumSize(window,1000,680);
    ThermalUi *u=calloc(1,sizeof(*u));if(!u)return 1;assembly_init(&u->assembly);assembly_editor_load(u);u->field=-1;thermal_workbench_preset(&u->model,0);
    thermal_activate();SDL_RaiseWindow(window);SDL_Delay(100);drain(u,window);thermal_paint_size(renderer,u->width,u->height);
    char endpoint[104]={0};int agent=test||!assembly_control_endpoint(endpoint,sizeof endpoint)?-1:assembly_socket_open(endpoint);
    if(!test)fprintf(stderr,"TS8 agent profile=%s endpoint %s status=%s instance=%s\n",assembly_control_profile(),endpoint,agent>=0?"ready":"unavailable",u->assembly.instance);
    if(test)self_test(u,window,renderer,font,argv[2]);
    else {Uint64 last=SDL_GetTicks64();int first_frame=1;
        while(!u->done){drain(u,window);uint64_t revision=u->assembly.revision;assembly_socket_poll(agent,&u->assembly);
            if(revision!=u->assembly.revision){thermal_ui_cancel(u);u->heated_mode=u->assembly.heated_focus;u->assembly_mode=!u->heated_mode;u->coupled_mode=0;u->model.running=u->coupled.running=0;if(u->heated_mode&&!u->assembly.study_focus)u->study_mode=0;if(!u->heated_mode)assembly_editor_load(u);else if(u->assembly.study_focus){u->study_mode=1;if(!strcmp(u->assembly.study_operation,"compare")||!strcmp(u->assembly.study_operation,"export")||!strcmp(u->assembly.study_operation,"replay")){u->study_editor.comparison=1;u->study_editor.page=0;}else if(!strcmp(u->assembly.study_operation,"example")||!strcmp(u->assembly.study_operation,"replace")||!strcmp(u->assembly.study_operation,"open")||!strcmp(u->assembly.study_operation,"clone"))u->study_editor.comparison=0;if(!strncmp(u->assembly.study_operation,"import_",7)){if(!strcmp(u->assembly.study_operation,"import_esp"))u->study_editor.import_previous_comparison=u->study_editor.comparison;u->study_editor.comparison=!strcmp(u->assembly.study_operation,"import_cancel")?u->study_editor.import_previous_comparison:0;u->study_editor.import_details=!strcmp(u->assembly.study_operation,"import_accept");}thermal_study_load(u);}thermal_ui_layout(u,u->width,u->height);snprintf(u->editor.message,sizeof u->editor.message,"Agent command applied through shared dispatcher; revision %llu.",(unsigned long long)u->assembly.revision);}
            Uint64 now=SDL_GetTicks64();double elapsed=(now-last)/1000.;last=now;
            thermal_ui_tick(u,elapsed);
            if(u->window.presentable){thermal_paint_size(renderer,u->width,u->height);thermal_ui_draw(u,renderer,font);if(!thermal_paint_present(renderer))u->done=1;
                else if(first_frame){fprintf(stderr,"Conduct viewer presented first frame: %s\n",SDL_GetWindowTitle(window));first_frame=0;}}SDL_Delay(8);
        }
    }
    int paint_ok=renderer->valid;assembly_socket_close(agent,endpoint);thermal_coupled_close(&u->coupled);receiver_report_close(&u->assembly);study_close(&u->assembly);cJSON_Delete(u->assembly.study);cJSON_Delete(u->study_editor.draft);cJSON_Delete(u->assembly.heated_document);free(u);TTF_CloseFont(font);thermal_paint_shutdown(renderer);free(renderer);SDL_DestroyWindow(window);TTF_Quit();SDL_Quit();return paint_ok?0:1;
}
