#ifndef THERMAL_SIM_DURABLE_H
#define THERMAL_SIM_DURABLE_H
#include <stdint.h>
#include "thermal_sim/participant.h"
#include <stdio.h>
int thermal_sim_durable_create(const char *model,const char *run,uint64_t domain,uint64_t numerator,uint64_t denominator,FILE *out,FILE *err);
int thermal_sim_durable_run(const char *run,uint64_t stop,int fault,FILE *out,FILE *err);
int thermal_sim_durable_inspect(const char *run,FILE *out,FILE *err);
/* UI/session copied-state bridge; same immutable material-rod-v1 wire profile. */
int thermal_sim_durable_snapshot(const char *run,ThermalSimParticipantPlan *plan,ThermalSimParticipantState *state);
int thermal_sim_durable_export(const char *model,size_t length,const ThermalSimParticipantPlan *plan,const ThermalSimParticipantState *state,const char *run);

#endif
