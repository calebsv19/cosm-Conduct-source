#include "ui/ui.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static void click(ThermalUi *u,unsigned id){thermal_test_click(u,id);}
static void capture(ThermalUi *u,ThermalPaint *r,TTF_Font *font,const char *out,const char *name){thermal_ui_layout(u,u->width,u->height);thermal_ui_draw(u,r,font);char path[4096];snprintf(path,sizeof path,"%s/%s.bmp",out,name);assert(thermal_paint_capture(r,path));}
void thermal_heated_ui_test(ThermalUi *u,SDL_Window *w,ThermalPaint *r,TTF_Font *font,const char *out){
 (void)w;const char *path=getenv("THERMAL_HEATED_TEST_EXPERIMENT");if(!path){puts("SKIP heated UI: no selected experiment fixture");return;}unsigned checks=0;
 click(u,38);assert(u->heated_mode&&!u->assembly_mode&&!u->coupled_mode);checks++;
 assert(thermal_heated_file(u,path)&&u->assembly.heated_document);checks++;
 capture(u,r,font,out,"heated-free");cJSON *before=cJSON_Duplicate(u->assembly.heated_document,1);checks++;
 click(u,40);assert(u->assembly.heated_case==1);capture(u,r,font,out,"heated-restrained");checks++;
 unsigned old=u->assembly.heated_sample;click(u,41);assert(u->assembly.heated_sample==old-1);click(u,42);assert(u->assembly.heated_sample==old);checks++;
 click(u,44);assert(u->assembly.heated_cell==1);click(u,43);assert(u->assembly.heated_cell==0);checks++;
 click(u,45);assert(u->assembly.heated_provenance);capture(u,r,font,out,"heated-provenance");checks++;
 click(u,96);assert(u->provenance_page==1);click(u,96);assert(u->provenance_page==2);capture(u,r,font,out,"heated-provenance-last");click(u,95);click(u,95);assert(u->provenance_page==0);assert(cJSON_Compare(before,u->assembly.heated_document,1));checks++;
 u->assembly.human_draft=1;assert(!thermal_heated_file(u,path)&&u->assembly.human_draft);u->assembly.human_draft=0;checks++;
 assert(!thermal_heated_file(u,"/private/tmp/no-such-heated-experiment")&&cJSON_Compare(before,u->assembly.heated_document,1));checks++;
 click(u,1);assert(!u->heated_mode&&u->model.preset==0);click(u,38);assert(u->heated_mode&&u->assembly.heated_document);checks++;
 cJSON_Delete(before);click(u,1);printf("PASS heated UI: %u linked case/time/cell/provenance/native-refusal/render checks\n",checks);
}
