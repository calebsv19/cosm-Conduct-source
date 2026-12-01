#ifndef THERMAL_PAINT_H
#define THERMAL_PAINT_H
#include "kit_ui.h"
#include "kit_ui_interaction.h"
#include "vk_renderer.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
typedef struct ThermalPaint {
 KitRenderContext context;VkRenderer renderer;SDL_Window *window;
 KitRenderFrame frame;KitRenderCommandBuffer buffer;KitRenderCommand *commands;
 char (*labels)[1024];unsigned labels_used;KitRenderVec2 *points;unsigned points_used;
 KitRenderColor color;SDL_Rect clip;int split_x,clipped,width,height,active,valid;
} ThermalPaint;
int thermal_paint_init(ThermalPaint *,SDL_Window *,const char *font);
void thermal_paint_shutdown(ThermalPaint *);
void thermal_paint_size(ThermalPaint *,int,int);
int thermal_paint_present(ThermalPaint *);
int thermal_paint_capture(ThermalPaint *,const char *);
void thermal_paint_text(ThermalPaint *,int,int,const char *,KitRenderColor);
int thermal_paint_measure(ThermalPaint *,const char *,int *,int *);
void thermal_paint_color(ThermalPaint *,Uint8,Uint8,Uint8,Uint8);
void thermal_paint_clear(ThermalPaint *);
void thermal_paint_fill(ThermalPaint *,const SDL_Rect *);
void thermal_paint_outline(ThermalPaint *,const SDL_Rect *);
void thermal_paint_line(ThermalPaint *,float,float,float,float);
void thermal_paint_clip(ThermalPaint *,const SDL_Rect *);
void thermal_paint_graph(ThermalPaint *,const KitRenderFrame *);
void thermal_paint_button(ThermalPaint *,const KitUiInteractionControl *,const KitUiButtonSpec *);
#endif
