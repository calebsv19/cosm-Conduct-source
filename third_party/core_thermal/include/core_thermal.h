#ifndef CORE_THERMAL_H
#define CORE_THERMAL_H

/* TS1 constant-property two-body profile. SI: J/K, W/K, J, K, W, seconds.
 * Energies use E=C*T with zero at 0 K. Positive power/transfer enters a body.
 * No allocation, IO, clock, UI or global mutable state. */
typedef struct {
    double capacity_j_per_k[2];
    double conductance_w_per_k;
} CoreThermalModel;
typedef struct { double energy_j[2]; } CoreThermalState;
typedef struct {
    CoreThermalState state;
    double temperature_k[2];
    double transfer_into_0_j;
    double external_j[2];
    double stored_change_j;
    double balance_residual_j;
} CoreThermalStep;
typedef enum {
    CORE_THERMAL_OK = 0,
    CORE_THERMAL_INVALID = 1,
    CORE_THERMAL_RANGE = 2,
    CORE_THERMAL_NOT_CONVERGED = 3
} CoreThermalStatus;

/* Capacity [1e-6,1e12], conductance [0,1e12], temperature [0,1e6].
 * Step duration [1e-9,1e9], |power| <= 1e12. All inputs must be finite.
 * Step checks the entire continuous temperature trajectory, not just endpoints.
 * Every failure leaves output byte-for-byte unchanged. No input is modified.
 * Output/input overlap is unsupported. Caller commits result.state on OK. */
CoreThermalStatus core_thermal_init(const CoreThermalModel *model,
    const double temperature_k[2], CoreThermalState *out);
CoreThermalStatus core_thermal_step(const CoreThermalModel *model,
    const CoreThermalState *accepted, const double power_w[2], double dt_s,
    CoreThermalStep *out);
#endif
