/* Source-build paths with explicit launcher environment overrides. */
#ifndef THERMAL_PORTABLE_PATHS_H
#define THERMAL_PORTABLE_PATHS_H
#include <stdlib.h>
#define THERMAL_CONTROL_DEFAULT_PROFILE "source"
#ifdef THERMAL_REPORT_TOOL
static inline char *thermal_report_tool_bundled(void){const char *v=getenv("THERMAL_REPORT_TOOL");return (char *)(v&&*v?v:THERMAL_REPORT_TOOL);}
#undef THERMAL_REPORT_TOOL
#define THERMAL_REPORT_TOOL thermal_report_tool_bundled()
#endif
#ifdef THERMAL_STUDY_TOOL
static inline char *thermal_study_tool_bundled(void){const char *v=getenv("THERMAL_STUDY_TOOL");return (char *)(v&&*v?v:THERMAL_STUDY_TOOL);}
#undef THERMAL_STUDY_TOOL
#define THERMAL_STUDY_TOOL thermal_study_tool_bundled()
#endif
#ifdef THERMAL_STUDY_NATIVE
static inline char *thermal_study_native_bundled(void){const char *v=getenv("THERMAL_STUDY_NATIVE");return (char *)(v&&*v?v:THERMAL_STUDY_NATIVE);}
#undef THERMAL_STUDY_NATIVE
#define THERMAL_STUDY_NATIVE thermal_study_native_bundled()
#endif
#ifdef THERMAL_STUDY_STRUCTURAL
static inline char *thermal_study_structural_bundled(void){const char *v=getenv("THERMAL_STUDY_STRUCTURAL");return (char *)(v&&*v?v:THERMAL_STUDY_STRUCTURAL);}
#undef THERMAL_STUDY_STRUCTURAL
#define THERMAL_STUDY_STRUCTURAL thermal_study_structural_bundled()
#endif
#ifdef THERMAL_HEATED_PYTHON
static inline char *thermal_heated_python_bundled(void){const char *v=getenv("THERMAL_HEATED_PYTHON");return (char *)(v&&*v?v:THERMAL_HEATED_PYTHON);}
#undef THERMAL_HEATED_PYTHON
#define THERMAL_HEATED_PYTHON thermal_heated_python_bundled()
#endif
#ifdef THERMAL_HEATED_TOOL
static inline char *thermal_heated_tool_bundled(void){const char *v=getenv("THERMAL_HEATED_TOOL");return (char *)(v&&*v?v:THERMAL_HEATED_TOOL);}
#undef THERMAL_HEATED_TOOL
#define THERMAL_HEATED_TOOL thermal_heated_tool_bundled()
#endif
#ifdef THERMAL_HEATED_DEMO
static inline char *thermal_heated_demo_bundled(void){const char *v=getenv("THERMAL_HEATED_DEMO");return (char *)(v&&*v?v:THERMAL_HEATED_DEMO);}
#undef THERMAL_HEATED_DEMO
#define THERMAL_HEATED_DEMO thermal_heated_demo_bundled()
#endif
#ifdef THERMAL_GUI_FONT
static inline char *thermal_gui_font_bundled(void){const char *v=getenv("THERMAL_APP_FONT");return (char *)(v&&*v?v:THERMAL_GUI_FONT);}
#undef THERMAL_GUI_FONT
#define THERMAL_GUI_FONT thermal_gui_font_bundled()
#endif
#ifdef THERMAL_RENDERER_ROOT
static inline char *thermal_renderer_root_bundled(void){const char *v=getenv("VK_RENDERER_SHADER_ROOT");return (char *)(v&&*v?v:THERMAL_RENDERER_ROOT);}
#undef THERMAL_RENDERER_ROOT
#define THERMAL_RENDERER_ROOT thermal_renderer_root_bundled()
#endif
#endif
