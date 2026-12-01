#include "paint.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define COMMANDS 32768u
static void result(ThermalPaint *p,CoreResult r){if(r.code!=CORE_OK){fprintf(stderr,"Thermal paint: %s\n",r.message);p->valid=0;}}
int thermal_paint_init(ThermalPaint *p,SDL_Window *w,const char *font){
 memset(p,0,sizeof(*p));p->window=w;p->valid=1;
 p->commands=calloc(COMMANDS,sizeof(*p->commands));p->labels=calloc(4096,sizeof(*p->labels));p->points=calloc(65536,sizeof(*p->points));if(!p->commands||!p->labels||!p->points)return 0;
 VkRendererConfig config;vk_renderer_config_set_defaults(&config);config.enable_validation=getenv("THERMAL_UI_VALIDATION")?VK_TRUE:VK_FALSE;
 if(vk_renderer_init(&p->renderer,w,&config)!=VK_SUCCESS)return 0;
 if(kit_render_context_init(&p->context,KIT_RENDER_BACKEND_VULKAN,CORE_THEME_PRESET_DARK_DEFAULT,CORE_FONT_PRESET_DAW_DEFAULT).code!=CORE_OK)return 0;
 for(int i=0;i<CORE_FONT_ROLE_COUNT;i++){p->context.font.roles[i].primary_path=font;p->context.font.roles[i].fallback_path=font;p->context.font.roles[i].point_size=16;}
 return kit_render_attach_external_backend(&p->context,&p->renderer).code==CORE_OK;
}
void thermal_paint_shutdown(ThermalPaint *p){vk_renderer_wait_idle(&p->renderer);kit_render_context_shutdown(&p->context);vk_renderer_shutdown(&p->renderer);free(p->commands);free(p->labels);free(p->points);}
void thermal_paint_size(ThermalPaint *p,int w,int h){p->width=w;p->height=h;vk_renderer_set_logical_size(&p->renderer,(float)w,(float)h);}
void thermal_paint_clear(ThermalPaint *p){
 if(p->active&&!thermal_paint_present(p))p->valid=0;
 p->labels_used=p->points_used=0;p->clipped=0;p->buffer=(KitRenderCommandBuffer){p->commands,COMMANDS,0};
 result(p,kit_render_begin_frame(&p->context,(unsigned)p->width,(unsigned)p->height,&p->buffer,&p->frame));p->active=1;result(p,kit_render_push_clear(&p->frame,p->color));
}
int thermal_paint_present(ThermalPaint *p){if(p->active){result(p,kit_render_end_frame(&p->context,&p->frame));p->active=0;}return p->valid;}
int thermal_paint_capture(ThermalPaint *p,const char *path){if(vk_renderer_request_capture(&p->renderer,path)!=VK_SUCCESS)return 0;return thermal_paint_present(p);}
void thermal_paint_color(ThermalPaint *p,Uint8 r,Uint8 g,Uint8 b,Uint8 a){p->color=(KitRenderColor){r,g,b,a};}
void thermal_paint_fill(ThermalPaint *p,const SDL_Rect *r){KitRenderRectCommand c={{r->x,r->y,r->w,r->h},0,p->color,kit_render_identity_transform()};result(p,kit_render_push_rect(&p->frame,&c));}
void thermal_paint_line(ThermalPaint *p,float x,float y,float bx,float by){KitRenderLineCommand c={{x,y},{bx,by},1,p->color,kit_render_identity_transform()};result(p,kit_render_push_line(&p->frame,&c));}
void thermal_paint_outline(ThermalPaint *p,const SDL_Rect *r){thermal_paint_line(p,r->x,r->y,r->x+r->w,r->y);thermal_paint_line(p,r->x+r->w,r->y,r->x+r->w,r->y+r->h);thermal_paint_line(p,r->x+r->w,r->y+r->h,r->x,r->y+r->h);thermal_paint_line(p,r->x,r->y+r->h,r->x,r->y);}
void thermal_paint_clip(ThermalPaint *p,const SDL_Rect *r){p->clipped=r!=NULL;if(r){p->clip=*r;result(p,kit_render_push_set_clip(&p->frame,(KitRenderRect){r->x,r->y,r->w,r->h}));}else result(p,kit_render_push_clear_clip(&p->frame));}
static const char *saved(ThermalPaint *p,const char *s){if(p->labels_used>=4096||strlen(s)>=1024){p->valid=0;return "";}char *out=p->labels[p->labels_used++];strcpy(out,s);return out;}
int thermal_paint_measure(ThermalPaint *p,const char *s,int *w,int *h){
 KitRenderTextMetrics m={0};CoreResult r=kit_render_measure_text(&p->context,CORE_FONT_ROLE_UI_REGULAR,CORE_FONT_TEXT_SIZE_BASIC,s,&m);*w=(int)m.width_px;*h=(int)m.height_px;return r.code==CORE_OK;
}
void thermal_paint_text(ThermalPaint *p,int x,int y,const char *s,KitRenderColor color){
 if(!s||!*s)return;float right=p->clipped?p->clip.x+p->clip.w:p->width;if(p->split_x>0){float edge=x<208?208:x<p->split_x?p->split_x:p->width;if(right>edge)right=edge;}float width=right-x-2;if(width<=0)return;
 KitUiContext ui;result(p,kit_ui_context_init(&ui,&p->context));char fitted[1024];KitUiTextFitResult fit;CoreFontTextSizeTier tiers[]={CORE_FONT_TEXT_SIZE_BASIC};
 result(p,kit_ui_fit_text_to_rect(&ui,s,CORE_FONT_ROLE_UI_REGULAR,tiers,1,width,24,fitted,sizeof(fitted),&fit));
 CoreThemeColorToken token=color.b>240&&color.r<100?CORE_THEME_COLOR_ACCENT_PRIMARY:CORE_THEME_COLOR_TEXT_PRIMARY;
 /* App labels use top-left coordinates; kit_render text origins are vertically centered. */
 int measured_w,measured_h;if(!thermal_paint_measure(p,fitted,&measured_w,&measured_h)){p->valid=0;return;}
 KitRenderTextCommand c={{x,y+measured_h*.5f},saved(p,fitted),CORE_FONT_ROLE_UI_REGULAR,CORE_FONT_TEXT_SIZE_BASIC,token,kit_render_identity_transform()};result(p,kit_render_push_text(&p->frame,&c));
}
void thermal_paint_button(ThermalPaint *p,const KitUiInteractionControl *control,const KitUiButtonSpec *spec){
 KitUiContext ui;result(p,kit_ui_context_init(&ui,&p->context));KitUiButtonAppearance a;KitUiButtonLayout l;kit_ui_button_appearance_preset(KIT_UI_BUTTON_APPEARANCE_COMPACT_ROUNDED,&a);kit_ui_button_layout_from_appearance(&a,&l);
 KitUiButtonSpec copy=*spec;copy.label=" ";result(p,kit_ui_draw_button_spec_appearance(&ui,&p->frame,control->bounds,&copy,&l,&a));
 KitRenderRect rect=control->bounds;rect.x+=12;rect.width-=24;char fitted[1024];KitUiTextFitResult fit;CoreFontTextSizeTier tiers[]={CORE_FONT_TEXT_SIZE_BASIC,CORE_FONT_TEXT_SIZE_CAPTION};
 result(p,kit_ui_fit_text_to_rect(&ui,spec->label,CORE_FONT_ROLE_UI_REGULAR,tiers,2,rect.width,rect.height,fitted,sizeof(fitted),&fit));
 result(p,kit_ui_draw_label_custom(&ui,&p->frame,rect,saved(p,fitted),spec->state.disabled?CORE_THEME_COLOR_TEXT_MUTED:CORE_THEME_COLOR_TEXT_PRIMARY,CORE_FONT_ROLE_UI_REGULAR,fit.text_tier));
}
void thermal_paint_graph(ThermalPaint *p,const KitRenderFrame *f){
 for(size_t i=0;i<f->command_buffer->count;i++){KitRenderCommand c=f->command_buffer->commands[i];
  if(c.kind==KIT_RENDER_CMD_POLYLINE){unsigned n=c.data.polyline.point_count;if(p->points_used+n>65536){p->valid=0;return;}memcpy(p->points+p->points_used,c.data.polyline.points,n*sizeof(*p->points));c.data.polyline.points=p->points+p->points_used;p->points_used+=n;}
  if(c.kind==KIT_RENDER_CMD_TEXT)c.data.text.text=saved(p,c.data.text.text);
  if(p->buffer.count>=p->buffer.capacity){p->valid=0;return;}p->buffer.commands[p->buffer.count++]=c;
 }
}
