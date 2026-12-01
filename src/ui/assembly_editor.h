#ifndef THERMAL_ASSEMBLY_EDITOR_H
#define THERMAL_ASSEMBLY_EDITOR_H
#include "paint.h"
#include "assembly/assembly.h"
#include <SDL.h>
typedef struct {
 AssemblyScenario draft;unsigned section,phase,layer,example,sample,cell,fields;
 char values[14][192],message[256];SDL_Rect rects[14];int field;
} AssemblyEditor;
struct ThermalUi;
void assembly_editor_load(struct ThermalUi *u);
void assembly_editor_layout(struct ThermalUi *u);
int assembly_editor_activate(struct ThermalUi *u,unsigned id);
int assembly_editor_event(struct ThermalUi *u,const SDL_Event *event);
void assembly_editor_draw(struct ThermalUi *u,ThermalPaint *r,void *font);
int assembly_editor_file(struct ThermalUi *u,unsigned intent,const char *path);
#endif
