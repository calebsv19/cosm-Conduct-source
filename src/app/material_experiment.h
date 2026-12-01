#ifndef THERMAL_SIM_MATERIAL_EXPERIMENT_H
#define THERMAL_SIM_MATERIAL_EXPERIMENT_H
#include "core_thermal_material_rod.h"
#include <stdio.h>
typedef struct {
    CoreThermalMaterialRod model;
    double initial_k[CORE_THERMAL_ROD_MAX_CELLS],power_w[CORE_THERMAL_ROD_MAX_CELLS];
    double dt_s;unsigned steps;
} ThermalSimMaterialExperiment;
int thermal_sim_material_load_stream(FILE *file,ThermalSimMaterialExperiment *out);
int thermal_sim_material_load(const char *path,ThermalSimMaterialExperiment *out);
int thermal_sim_material_run(const ThermalSimMaterialExperiment *e,FILE *out,FILE *err);
#endif
