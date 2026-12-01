#include "ui/ui.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const cJSON *get(const cJSON *j,const char *k){return cJSON_GetObjectItemCaseSensitive(j,k);}
static void click(ThermalUi *u,unsigned id){thermal_test_click(u,id);}
static void capture(ThermalUi *u,ThermalPaint *r,TTF_Font *font,const char *out,const char *name){thermal_ui_layout(u,u->width,u->height);thermal_ui_draw(u,r,font);char path[4096];snprintf(path,sizeof path,"%s/%s.bmp",out,name);assert(thermal_paint_capture(r,path));}
static void wait_worker(ThermalUi *u){Uint64 end=SDL_GetTicks64()+60000;while(u->assembly.study_busy&&SDL_GetTicks64()<end){thermal_ui_tick(u,.01);SDL_Delay(5);}assert(!u->assembly.study_busy);assert(get(u->assembly.study,"result"));}
void thermal_study_ui_test(ThermalUi *u,SDL_Window *window,ThermalPaint *r,TTF_Font *font,const char *out){
 (void)window;unsigned checks=0;click(u,38);click(u,47);assert(u->heated_mode&&u->study_mode&&u->study_editor.draft);checks++;
 for(unsigned i=0;i<u->count;i++)for(unsigned j=i+1;j<u->count;j++){KitRenderRect a=u->controls[i].bounds,b=u->controls[j].bounds;if(a.x<0||b.x<0)continue;assert(!(a.x<b.x+b.width&&b.x<a.x+a.width&&a.y<b.y+b.height&&b.y<a.y+a.height));}checks++;capture(u,r,font,out,"study-editor");
 /* Real text owner and invalid-draft/agent refusal; no direct replacement of accepted state. */
 SDL_Rect field=u->study_editor.rects[0];SDL_Event e={0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=field.x+4;e.button.y=field.y+4;thermal_ui_event(u,&e);assert(u->field==0);e.type=SDL_TEXTINPUT;strcpy(e.text.text,"Native UI variant");thermal_ui_event(u,&e);assert(u->assembly.human_draft);checks++;
 cJSON *request=assembly_request(&u->assembly,"study_example",cJSON_CreateObject());char *bytes=cJSON_PrintUnformatted(request),*reply=assembly_message(&u->assembly,bytes,strlen(bytes));assert(reply&&strstr(reply,"human_draft_pending"));free(bytes);free(reply);cJSON_Delete(request);checks++;
 e=(SDL_Event){0};e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_RETURN;thermal_ui_event(u,&e);assert(!u->assembly.human_draft&&!strcmp(get(get(u->assembly.study,"draft"),"name")->valuestring,"Native UI variant"));checks++;
 click(u,50);assert(u->study_editor.page==1);click(u,49);assert(u->study_editor.page==0);checks++;
 char path[4096];snprintf(path,sizeof path,"%s/study-scenario.json",out);assert(thermal_study_file(u,52,path));assert(!thermal_study_file(u,52,path));assert(thermal_study_file(u,53,path));checks++;
 if(getenv("CONDUCT_STRUCT_TOOLS")&&*THERMAL_STUDY_STRUCTURAL){
 snprintf(path,sizeof path,"%s/study-run-a",out);assert(thermal_study_file(u,54,path)&&u->assembly.study_busy);wait_worker(u);click(u,57);assert(get(u->assembly.study,"baseline"));checks++;
 click(u,55);assert(strstr(get(get(u->assembly.study,"draft"),"name")->valuestring,"variant"));click(u,48);assert(u->study_editor.example==1);checks++;
 snprintf(path,sizeof path,"%s/study-run-b",out);assert(thermal_study_file(u,54,path));wait_worker(u);click(u,58);assert(u->study_editor.comparison&&get(u->assembly.study,"comparison"));capture(u,r,font,out,"study-comparison");checks++;
 snprintf(path,sizeof path,"%s/study-pair",out);assert(thermal_study_file(u,59,path));assert(thermal_study_file(u,60,path));checks++;
 click(u,62);assert(!u->study_mode&&u->assembly.heated_document);capture(u,r,font,out,"study-linked-result-b");click(u,47);assert(u->study_mode);checks++;
 click(u,65);assert(!u->study_mode);click(u,47);click(u,63);capture(u,r,font,out,"study-roundtrip-editor");checks++;
 }else puts("SKIP study UI paired solves: Struct executable and tools required");
 /* Local invalid scalar edit retains the accepted scenario and revision. */
 thermal_study_load(u);field=u->study_editor.rects[2];e=(SDL_Event){0};e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;e.button.x=field.x+4;e.button.y=field.y+4;thermal_ui_event(u,&e);assert(u->field==2);e.type=SDL_TEXTINPUT;strcpy(e.text.text,"-1");thermal_ui_event(u,&e);e=(SDL_Event){0};e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_RETURN;thermal_ui_event(u,&e);assert(u->assembly.human_draft);click(u,64);assert(!u->assembly.human_draft);checks++;
 const char *esp=getenv("THERMAL_TEST_ESP_EXPORT");if(esp){
  char *before=assembly_print_exact(get(u->assembly.study,"draft"));assert(thermal_study_file(u,69,esp));assert(get(u->assembly.study,"import_review"));capture(u,r,font,out,"esp-import-review");checks++;
  thermal_ui_layout(u,u->width,u->height);for(unsigned i=0;i<u->count;i++)for(unsigned j=i+1;j<u->count;j++){KitRenderRect a=u->controls[i].bounds,b=u->controls[j].bounds;if(a.x<0||b.x<0)continue;assert(!(a.x<b.x+b.width&&b.x<a.x+a.width&&a.y<b.y+b.height&&b.y<a.y+a.height));}checks++;
  click(u,70);assert(cJSON_GetArraySize(get(get(get(u->assembly.study,"import_review"),"receipt"),"allocations"))==1);click(u,71);assert(cJSON_GetArraySize(get(get(get(u->assembly.study,"import_review"),"receipt"),"allocations"))==3);checks++;
  click(u,73);char *after=assembly_print_exact(get(u->assembly.study,"draft"));assert(!strcmp(before,after));free(after);checks++;
  assert(thermal_study_file(u,69,esp));click(u,72);assert(!get(u->assembly.study,"import_review")&&get(u->assembly.study,"import_info"));capture(u,r,font,out,"esp-import-accepted");checks++;
  snprintf(path,sizeof path,"%s/esp-thermal-only",out);assert(thermal_study_file(u,74,path));wait_worker(u);assert(!strcmp(get(get(get(u->assembly.study,"draft"),"electrical"),"source_path")->valuestring,esp));checks++;
  click(u,76);after=assembly_print_exact(get(u->assembly.study,"draft"));assert(!strcmp(before,after));free(before);free(after);checks++;
 }
 click(u,1);printf("PASS study UI: %u editor, validation, and available integration checks\n",checks);
}
