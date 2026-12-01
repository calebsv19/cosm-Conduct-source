#ifndef CORE_THERMAL_MATERIAL_H
#define CORE_THERMAL_MATERIAL_H
#include "core_thermal.h"
/* Affine volumetric Cv(T) and conductivity k(T), admitted only on [min,max].
 * hv(T) is J/m3 relative to hv(min)=0. No phase change or extrapolation. */
typedef struct {
    double min_k,max_k;
    double cv_min_j_per_m3_k,cv_max_j_per_m3_k;
    double conductivity_min_w_per_m_k,conductivity_max_w_per_m_k;
} CoreThermalMaterial;
typedef struct {
    double capacity_j_per_m3_k,conductivity_w_per_m_k,enthalpy_j_per_m3;
} CoreThermalProperties;
typedef struct { double resistance_m2_k_per_w; } CoreThermalContact;
CoreThermalStatus core_thermal_material_evaluate(const CoreThermalMaterial *material,
    double temperature_k,CoreThermalProperties *out);
CoreThermalStatus core_thermal_material_invert(const CoreThermalMaterial *material,
    double enthalpy_j_per_m3,double *temperature_k);
/* All area-specific resistances in m2*K/W; G in W/K. Perfect contact has R=0.
 * Bulk half resistances are dx/(2*k). Total resistance must be positive. */
CoreThermalStatus core_thermal_contact_conductance(double area_m2,
    double left_half_resistance,double right_half_resistance,
    const CoreThermalContact *contact,double *out_w_per_k);
#endif
