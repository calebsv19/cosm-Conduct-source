#ifndef THERMAL_UI_H
#define THERMAL_UI_H
#include "paint.h"
#include "workbench/session.h"
#include "workbench/coupled.h"
#include "kit_ui_interaction_sdl.h"
#include "kit_ui_text_edit_sdl.h"
#include "kit_ui_window_sdl.h"
#include <SDL_ttf.h>
#include "assembly_editor.h"
typedef struct {cJSON *draft,*nodes[96];unsigned total,page,fields,example;int comparison,import_details,import_previous_comparison;char labels[96][96],values[8][512];SDL_Rect rects[8];} StudyEditor;
typedef struct ThermalUi {
    char report_message[192];unsigned report_example;int report_provenance;
    SDL_Rect workspace,inspector;int inspector_scroll;unsigned provenance_page;
    struct {char query[64],message[192];KitUiTextEdit edit;int focused,selected,scroll;} browser;
    StudyEditor study_editor;int study_mode;
    ThermalWorkbench model;int heated_mode;char heated_message[200];
    AssemblySession assembly;AssemblyEditor editor;int assembly_mode;
    ThermalCoupledWorkbench coupled;int coupled_mode;
    KitUiInteractionContext buttons;KitUiInteractionControl controls[160];
    KitUiTextEdit edit;int field,done;unsigned count;
    SDL_Rect fields[5];int width,height;double playback_credit;KitUiWindowState window;
} ThermalUi;
void thermal_study_ui_test(ThermalUi *u,SDL_Window *window,ThermalPaint *r,TTF_Font *font,const char *out);
void thermal_study_load(ThermalUi *u);
void thermal_study_layout(ThermalUi *u);
int thermal_study_activate(ThermalUi *u,unsigned id);
int thermal_study_file(ThermalUi *u,unsigned intent,const char *path);
int thermal_study_event(ThermalUi *u,const SDL_Event *event);
int thermal_import_draw(ThermalUi *u,ThermalPaint *r,TTF_Font *font);
void thermal_study_draw(ThermalUi *u,ThermalPaint *r,TTF_Font *font);
void thermal_heated_layout(ThermalUi *u);
int thermal_heated_activate(ThermalUi *u,unsigned id);
int thermal_heated_file(ThermalUi *u,const char *path);
void thermal_heated_draw(ThermalUi *u,ThermalPaint *r,TTF_Font *font);
void thermal_heated_ui_test(ThermalUi *u,SDL_Window *w,ThermalPaint *r,TTF_Font *font,const char *out);
void thermal_report_layout(ThermalUi *);
int thermal_report_activate(ThermalUi *,unsigned);
int thermal_report_file(ThermalUi *,unsigned,const char *);
void thermal_report_draw(ThermalUi *,ThermalPaint *);
void thermal_ui_tick(ThermalUi *u,double wall_seconds);
void thermal_ui_refresh_window(ThermalUi *u,SDL_Window *window);
void thermal_shell_layout(ThermalUi *);
void thermal_shell_draw(ThermalUi *,ThermalPaint *);
int thermal_browser_event(ThermalUi *,const SDL_Event *);
int thermal_browser_activate(ThermalUi *,unsigned);
int thermal_ui_activate(ThermalUi *,unsigned);
int thermal_basic_pending(const ThermalUi *);
void thermal_basic_revert(ThermalUi *);
void thermal_test_click(ThermalUi *,unsigned);
void thermal_compact_ui_test(ThermalUi *,SDL_Window *,ThermalPaint *,TTF_Font *,const char *);
void thermal_ui_layout(ThermalUi *u,int width,int height);
void thermal_ui_cancel(ThermalUi *u);
/* Returns native Save/Open intent; the host owns modal execution. */
int thermal_ui_event(ThermalUi *u,const SDL_Event *event);
void thermal_ui_coupled_draw(ThermalUi *u,ThermalPaint *renderer,TTF_Font *font);
void thermal_ui_paint_frame(ThermalPaint *renderer,KitRenderFrame *frame);
void thermal_assembly_ui_test(ThermalUi *u,SDL_Window *window,ThermalPaint *renderer,TTF_Font *font,const char *output);
void thermal_coupled_ui_test(ThermalUi *u,SDL_Window *window,ThermalPaint *renderer,TTF_Font *font,const char *output);
void thermal_ui_draw(ThermalUi *u,ThermalPaint *renderer,TTF_Font *font);
int thermal_choose_path(int saving,char *path,size_t capacity);
#endif
