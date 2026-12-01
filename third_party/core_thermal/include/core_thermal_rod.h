#ifndef CORE_THERMAL_ROD_H
#define CORE_THERMAL_ROD_H
#include "core_thermal.h"
#define CORE_THERMAL_ROD_MAX_CELLS 256

typedef enum { CORE_THERMAL_INSULATED=0, CORE_THERMAL_RESERVOIR=1 } CoreThermalEndKind;
typedef struct { CoreThermalEndKind kind; double temperature_k; } CoreThermalEnd;
typedef struct {
    unsigned count;
    double area_m2;
    double width_m[CORE_THERMAL_ROD_MAX_CELLS];
    double conductivity_w_per_m_k[CORE_THERMAL_ROD_MAX_CELLS];
    double capacity_j_per_m3_k[CORE_THERMAL_ROD_MAX_CELLS];
    CoreThermalEnd end[2];
} CoreThermalRod;
typedef struct {
    unsigned count;
    double energy_j[CORE_THERMAL_ROD_MAX_CELLS];
} CoreThermalRodState;
typedef struct {
    CoreThermalRodState state;
    double temperature_k[CORE_THERMAL_ROD_MAX_CELLS];
    /* Face 0 points from left reservoir into cell 0; face count from last
     * cell into right reservoir. Every internal face points left to right. */
    double face_transfer_j[CORE_THERMAL_ROD_MAX_CELLS+1];
    double source_j, sink_j;
    double boundary_into_j[2];
    double stored_change_j, balance_residual_j;
} CoreThermalRodStep;

/* Constant-property, 1D orthogonal cells, perfect internal contact. No IO/alloc.
 * Fixed model/state correspondence and disjoint input/output storage required.
 * All failures preserve output bytes; caller commits candidate.state on OK.
 * Init admits 1..256 cells; step duration [1e-9,1e9], |cell power|<=1e12.
 * See module README for SI bounds and conditioning/refinement limitations. */
CoreThermalStatus core_thermal_rod_init(const CoreThermalRod *model,
    const double *temperature_k, CoreThermalRodState *out);
CoreThermalStatus core_thermal_rod_step(const CoreThermalRod *model,
    const CoreThermalRodState *accepted, const double *power_w, double dt_s,
    CoreThermalRodStep *out);
#endif
