#ifndef THERMAL_SIM_EXPERIMENT_H
#define THERMAL_SIM_EXPERIMENT_H
#include "core_thermal.h"
#include <stdio.h>
typedef struct {
    CoreThermalModel model;
    double initial_k[2];
    double power_w[2];
    double dt_s;
    unsigned steps;
} ThermalSimExperiment;
int thermal_sim_experiment_parse(ThermalSimExperiment *out, char **values);
int thermal_sim_experiment_run(const ThermalSimExperiment *experiment, FILE *out, FILE *err);
#endif
