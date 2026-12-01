#ifndef THERMAL_COUPLED_RUNNER_H
#define THERMAL_COUPLED_RUNNER_H
#include <stdint.h>
#define THERMAL_COUPLED_SAMPLES 801
/* Immutable physical TS5 profile; scenario hot/cold/zero/affine/diffuse = 0..4. */
typedef struct { unsigned grid,rate,window,scenario; } ThermalCoupledConfig;
typedef struct {
 uint64_t tick;
 double temperature_k[3],q_j,gas_change_j,solid_change_j,power_w;
 double mapping_residual_j,time_residual_j,joint_residual_j;
} ThermalCoupledSample;
typedef struct {
 ThermalCoupledConfig config;unsigned count;
 char provenance[65];
 ThermalCoupledSample samples[THERMAL_COUPLED_SAMPLES];
} ThermalCoupledTrace;
typedef struct ThermalCoupledRunner ThermalCoupledRunner;
int thermal_coupled_config_valid(ThermalCoupledConfig config);
ThermalCoupledRunner *thermal_coupled_create(ThermalCoupledConfig config);
void thermal_coupled_destroy(ThermalCoupledRunner *runner);
/* Success publishes one joint window and one copied sample. Failure publishes neither. */
int thermal_coupled_step(ThermalCoupledRunner *runner);
const ThermalCoupledTrace *thermal_coupled_trace(const ThermalCoupledRunner *runner);
int thermal_coupled_complete(const ThermalCoupledTrace *trace);
int thermal_coupled_trace_valid(const ThermalCoupledTrace *trace);
int thermal_coupled_comparable(const ThermalCoupledTrace *a,const ThermalCoupledTrace *b);
double thermal_coupled_difference(const ThermalCoupledTrace *a,const ThermalCoupledTrace *b);
/* Completed observations only; no native checkpoint or restart representation. */
int thermal_coupled_export(const char *directory,const ThermalCoupledTrace *trace,const ThermalCoupledTrace *reference);
int thermal_coupled_import(const char *directory,ThermalCoupledTrace *trace,ThermalCoupledTrace *reference);
#endif
