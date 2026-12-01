#ifndef THERMAL_WORKBENCH_COUPLED_H
#define THERMAL_WORKBENCH_COUPLED_H
#include "coupling/runner.h"
typedef struct {
 ThermalCoupledRunner *runner;ThermalCoupledTrace trace,reference;
 unsigned scenario,window,cursor;int running,replay;
 char message[192];
} ThermalCoupledWorkbench;
int thermal_coupled_new(ThermalCoupledWorkbench *s,unsigned scenario,unsigned window);
int thermal_coupled_advance(ThermalCoupledWorkbench *s);
int thermal_coupled_keep(ThermalCoupledWorkbench *s);
int thermal_coupled_load(ThermalCoupledWorkbench *s,const char *directory);
void thermal_coupled_close(ThermalCoupledWorkbench *s);
#endif
