#ifndef THERMAL_SIM_ROD_EXPERIMENT_H
#define THERMAL_SIM_ROD_EXPERIMENT_H
#include "core_thermal_rod.h"
#include <stdio.h>
typedef struct {
    CoreThermalRod model;
    double initial_k[CORE_THERMAL_ROD_MAX_CELLS];
    double power_w[CORE_THERMAL_ROD_MAX_CELLS];
    double dt_s;
    unsigned steps;
} ThermalSimRodExperiment;
int thermal_sim_rod_load(const char *path,ThermalSimRodExperiment *out);
int thermal_sim_rod_run(const ThermalSimRodExperiment *e,FILE *out,FILE *err);
#endif
