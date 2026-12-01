#ifndef THERMAL_WORKBENCH_SESSION_H
#define THERMAL_WORKBENCH_SESSION_H
#include "thermal_sim/participant.h"
#define THERMAL_HISTORY 1001
#define THERMAL_FIELDS 5
#define THERMAL_GUI_CELLS 256
/* Draft fields: initial K, cell power W, hot/cold reservoir K, contact m2 K/W. */
typedef struct {
    ThermalSimParticipantPlan plan;ThermalSimParticipantState state;
    int preset,running;unsigned history_count;
    float history_t[THERMAL_HISTORY],history_first[THERMAL_HISTORY],history_last[THERMAL_HISTORY];
    char draft[THERMAL_FIELDS][32],message[192];
} ThermalWorkbench;
const char *thermal_workbench_name(int preset);
int thermal_workbench_preset(ThermalWorkbench *s,int preset);
int thermal_workbench_apply(ThermalWorkbench *s);
int thermal_workbench_step(ThermalWorkbench *s);
int thermal_workbench_reset(ThermalWorkbench *s);
int thermal_workbench_save(const ThermalWorkbench *s,const char *run);
int thermal_workbench_open(ThermalWorkbench *s,const char *run);
double thermal_workbench_balance(const ThermalWorkbench *s);
int thermal_workbench_model_text(const ThermalSimParticipantPlan *p,char *text,size_t size);
#endif
