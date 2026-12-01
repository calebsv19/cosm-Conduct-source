#ifndef THERMAL_SIM_APP_INTERNAL_H
#define THERMAL_SIM_APP_INTERNAL_H

#include "experiment.h"
#include "rod_experiment.h"
#include "material_experiment.h"
#include "experiment/durable.h"
#include <stdbool.h>
#include <stdio.h>

typedef enum {
    THERMAL_SIM_HELP, THERMAL_SIM_VERSION, THERMAL_SIM_CAPABILITIES,
    THERMAL_SIM_SMOKE, THERMAL_SIM_TWO_BODY, THERMAL_SIM_ROD, THERMAL_SIM_MATERIAL, THERMAL_SIM_CREATE, THERMAL_SIM_RUN, THERMAL_SIM_INSPECT
} ThermalSimCommand;

typedef struct {
    bool ready;
    bool running;
} ThermalSimSession;

typedef struct {
    ThermalSimCommand command;
    bool trace;
    const char *durable_model,*durable_run;
    uint64_t durable_domain,durable_numerator,durable_denominator,durable_stop;
    ThermalSimExperiment experiment;
    ThermalSimRodExperiment rod;
    ThermalSimMaterialExperiment material;
    ThermalSimSession *session;
    FILE *out;
    FILE *err;
} ThermalSimApp;

int thermal_sim_app_bootstrap(ThermalSimApp *app, int argc, char **argv);
int thermal_sim_app_config_load(ThermalSimApp *app);
int thermal_sim_app_state_seed(ThermalSimApp *app);
int thermal_sim_app_subsystems_init(ThermalSimApp *app);
int thermal_sim_runtime_start(ThermalSimApp *app);
int thermal_sim_app_run_loop(ThermalSimApp *app);
void thermal_sim_app_shutdown(ThermalSimApp *app);
/* Internal test seam: failure after stage 1..6; zero disables injection.
 * Caller supplies a zeroed context with valid output/error streams. */
int thermal_sim_app_execute(ThermalSimApp *app, int argc, char **argv,
                            unsigned fail_after_stage);
#endif
