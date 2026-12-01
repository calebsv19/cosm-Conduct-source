#include "core_thermal.h"
#include "core_thermal_physical.h"
#include <float.h>
#include <math.h>
#include <stddef.h>

static int model_valid(const CoreThermalModel *m) {
    return m && isfinite(m->capacity_j_per_k[0]) &&
        isfinite(m->capacity_j_per_k[1]) && isfinite(m->conductance_w_per_k) &&
        m->capacity_j_per_k[0] >= 1e-6 && m->capacity_j_per_k[0] <= 1e12 &&
        m->capacity_j_per_k[1] >= 1e-6 && m->capacity_j_per_k[1] <= 1e12 &&
        m->conductance_w_per_k >= 0 && m->conductance_w_per_k <= 1e12;
}

static int temperature_valid(double t) { return isfinite(t) && t >= 0 && t <= 1e6; }

CoreThermalStatus core_thermal_init(const CoreThermalModel *m,
    const double t[2], CoreThermalState *out) {
    if (!model_valid(m) || !t || !out ||
        !temperature_valid(t[0]) || !temperature_valid(t[1])) return CORE_THERMAL_INVALID;
    CoreThermalState candidate = {{ct_zero_store(m->capacity_j_per_k[0],t[0]).joules,
                                   ct_zero_store(m->capacity_j_per_k[1],t[1]).joules}};
    *out = candidate;
    return CORE_THERMAL_OK;
}

/* Integral of G*(T1-T0). expm1 preserves weak/short exchange; the small-z
 * series preserves the powered component that 1 - (1-exp(-z))/z cancels.
 * At z<1e-3, omitted term z^5/720 is <1.4e-18 absolute. */
static double transfer(const CoreThermalModel *m, const double t[2],
                       const double p[2], double dt) {
    return ct_exchange(m->capacity_j_per_k[0],m->capacity_j_per_k[1],m->conductance_w_per_k,t[0],t[1],p[0],p[1],dt);
}

static int candidate_at(const CoreThermalModel *m, const CoreThermalState *s,
                        const double t[2], const double p[2], double dt,
                        CoreThermalStep *r) {
    double q = transfer(m, t, p, dt);
    r->transfer_into_0_j = q;
    double delta[2] = {ct_external(p[0],dt),ct_external(p[1],dt)};
    if (m->conductance_w_per_k > 0) {
        double c0=m->capacity_j_per_k[0], c1=m->capacity_j_per_k[1];
        CtPairDelta change;
        /* Algebraically P*dt +/- q, evaluated without cancellation of huge
         * opposing external/exchange amounts at stiff powered equilibrium. */
        ct_pair_delta(c0,c1,m->conductance_w_per_k,t[0],t[1],p[0],p[1],dt,&change);
        delta[0]=change.first;delta[1]=change.second;
    }
    for (int i = 0; i < 2; ++i) {
        r->external_j[i] = ct_external(p[i],dt);
        r->state.energy_j[i] = ct_add_energy(s->energy_j[i],delta[i]);
        r->temperature_k[i] = ct_zero_restore((CtZeroKelvinEnergy){r->state.energy_j[i]},m->capacity_j_per_k[i]);
        if (!temperature_valid(r->temperature_k[i])) return 0;
    }
    return isfinite(q);
}

CoreThermalStatus core_thermal_step(const CoreThermalModel *m,
    const CoreThermalState *s, const double p[2], double dt, CoreThermalStep *out) {
    if (!model_valid(m) || !s || !p || !out || !isfinite(dt) || dt < 1e-9 || dt > 1e9)
        return CORE_THERMAL_INVALID;
    double t[2];
    for (int i = 0; i < 2; ++i) {
        t[i] = ct_zero_restore((CtZeroKelvinEnergy){s->energy_j[i]},m->capacity_j_per_k[i]);
        if (!temperature_valid(t[i]) || !isfinite(p[i]) || fabs(p[i]) > 1e12)
            return CORE_THERMAL_INVALID;
    }
    CoreThermalStep r = {0};
    if (!candidate_at(m, s, t, p, dt, &r)) return CORE_THERMAL_RANGE;
    if (m->conductance_w_per_k > 0) {
        double lambda = ct_lambda(m->conductance_w_per_k,m->capacity_j_per_k[0],m->capacity_j_per_k[1]);
        double slope = ct_slope(p[0],p[1],m->capacity_j_per_k[0],m->capacity_j_per_k[1]);
        for (int i = 0; i < 2; ++i) {
            double initial = ct_initial_rate(p[i],m->conductance_w_per_k,t[1-i],t[i],m->capacity_j_per_k[i]);
            double b = initial - slope;
            if (b != 0) {
                double ratio = ct_extremum_ratio(slope,b);
                if (ratio > 0 && ratio < 1) {
                    double extremum = ct_extremum(ratio,lambda);
                    CoreThermalStep probe = {0};
                    if (extremum < dt && !candidate_at(m, s, t, p, extremum, &probe))
                        return CORE_THERMAL_RANGE;
                }
            }
        }
    }
    double d0 = ct_change(r.state.energy_j[0],s->energy_j[0]);
    double d1 = ct_change(r.state.energy_j[1],s->energy_j[1]);
    r.stored_change_j = ct_add_energy(d0,d1);
    r.balance_residual_j = ct_pair_residual(d0,r.external_j[0],d1,r.external_j[1]);
    double scale = ct_two_body_scale(s->energy_j[0],s->energy_j[1],r.state.energy_j[0],r.state.energy_j[1],r.external_j[0],r.external_j[1],r.transfer_into_0_j);
    if (!isfinite(r.balance_residual_j) || fabs(r.balance_residual_j) > 128*DBL_EPSILON*scale)
        return CORE_THERMAL_RANGE;
    *out = r;
    return CORE_THERMAL_OK;
}
