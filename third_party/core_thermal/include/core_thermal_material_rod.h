#ifndef CORE_THERMAL_MATERIAL_ROD_H
#define CORE_THERMAL_MATERIAL_ROD_H
#include "core_thermal_material.h"
#include "core_thermal_rod.h"
#define CORE_THERMAL_MATERIAL_MAX_ITERATIONS 96
/* A separate profile: energy reference is each fixed material's min temperature.
 * Do not reinterpret TS2 E=C*T state as material enthalpy. */
typedef struct {
    unsigned count;
    double area_m2;
    double width_m[CORE_THERMAL_ROD_MAX_CELLS];
    CoreThermalMaterial material[CORE_THERMAL_ROD_MAX_CELLS];
    CoreThermalContact contact[CORE_THERMAL_ROD_MAX_CELLS+1];
    CoreThermalEnd end[2];
} CoreThermalMaterialRod;
typedef struct { CoreThermalRodStep result; unsigned iterations; } CoreThermalMaterialRodStep;
CoreThermalStatus core_thermal_material_rod_init(const CoreThermalMaterialRod *model,
    const double *temperature_k,CoreThermalRodState *out);
/* Bounded damped Picard solve for backward-Euler enthalpy/face laws.
 * Every failure preserves accepted input and output bytes. No allocation/IO.
 * Model must remain fixed for state. Output/input overlap is unsupported. */
CoreThermalStatus core_thermal_material_rod_step(const CoreThermalMaterialRod *model,
    const CoreThermalRodState *accepted,const double *power_w,double dt_s,
    CoreThermalMaterialRodStep *out);
#endif
