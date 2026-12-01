#ifndef THERMAL_SIM_PARTICIPANT_H
#define THERMAL_SIM_PARTICIPANT_H
#include "core_thermal_material_rod.h"
#include "core_sim_exchange.h"
#define THERMAL_SIM_PARTICIPANT_VERSION 1u
#define THERMAL_SIM_PROFILE_MATERIAL_ROD 1u
/* Fixed model/initial state and domain must remain immutable for every call.
 * All results are copied values; no IO or hidden acceptance. Error/REPLAY leaves
 * output and accepted input unchanged. Disjoint output/input storage required. */
typedef struct {
    unsigned version,profile;uint64_t required_features;
    CoreThermalMaterialRod model;
    double initial_k[CORE_THERMAL_ROD_MAX_CELLS],power_w[CORE_THERMAL_ROD_MAX_CELLS];
    CoreSimTimebase timebase;CoreSimTimeRatio step_seconds;
    uint64_t step_ticks,total_steps;
} ThermalSimParticipantPlan;
typedef struct {
    CoreThermalRodState native;
    CoreSimTimePoint time;uint64_t completed_steps;
    double source_j,sink_j;
    double cell_exchange_j[CORE_THERMAL_ROD_MAX_CELLS];
    double faces_j[CORE_THERMAL_ROD_MAX_CELLS+1];
    uint64_t last_input_hash; /* zero for a step with no incoming transfer */
} ThermalSimParticipantState;
typedef struct {
    CoreSimChannelDesc channel;CoreSimExchangeRecord record;
    unsigned cells;double energy_j[CORE_THERMAL_ROD_MAX_CELLS];
} ThermalSimParticipantExchange;
typedef enum {
    THERMAL_SIM_PARTICIPANT_OK=0,THERMAL_SIM_PARTICIPANT_REPLAY=1,
    THERMAL_SIM_PARTICIPANT_INVALID=2,THERMAL_SIM_PARTICIPANT_UNSUPPORTED=3,
    THERMAL_SIM_PARTICIPANT_CONFLICT=4,THERMAL_SIM_PARTICIPANT_SOLVE_FAILED=5
} ThermalSimParticipantStatus;
ThermalSimParticipantStatus thermal_sim_participant_init(const ThermalSimParticipantPlan *plan,ThermalSimParticipantState *out);
ThermalSimParticipantStatus thermal_sim_participant_validate(const ThermalSimParticipantPlan *plan,const ThermalSimParticipantState *state);
ThermalSimParticipantStatus thermal_sim_participant_interval(const ThermalSimParticipantPlan *plan,uint64_t step_index,CoreSimTimeInterval *out);
/* The fixed v1 channel binds producer 2 -> thermal participant 1, quantity/unit/
 * support/adapter/profile IDs 1 = per-cell integrated thermal energy in joules.
 * One record per step, sequence 1. Availability/content evidence is caller-owned. */
ThermalSimParticipantStatus thermal_sim_participant_exchange_make(const ThermalSimParticipantPlan *plan,
    CoreSimTimeInterval interval,uint64_t producer_checkpoint_ref,const double *energy_j,ThermalSimParticipantExchange *out);
ThermalSimParticipantStatus thermal_sim_participant_stage(const ThermalSimParticipantPlan *plan,
    const ThermalSimParticipantState *accepted,CoreSimTimeInterval interval,
    const ThermalSimParticipantExchange *input,CoreSimTimePoint available_through,ThermalSimParticipantState *out);
ThermalSimParticipantStatus thermal_sim_participant_observe(const ThermalSimParticipantPlan *plan,
    const ThermalSimParticipantState *accepted,double *out_temperature_k);
#endif
