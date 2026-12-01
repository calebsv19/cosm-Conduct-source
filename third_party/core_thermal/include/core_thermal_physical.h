/* Private SI carriers and actual arithmetic. Optional compiler metadata only.
 * No runtime registry or public ABI. Raw restoration and model binding are
 * explicit declared boundaries; strict qualification selects arithmetic kernels. */
#ifndef CORE_THERMAL_PHYSICAL_H
#define CORE_THERMAL_PHYSICAL_H
#if defined(CORE_THERMAL_UNITS) || defined(CORE_THERMAL_PHYSICAL)
#include <fisics/extensions.h>
#define CT_DIM(x) FISICS_DIM(x)
#else
#define CT_DIM(x)
#endif
#ifdef CORE_THERMAL_PHYSICAL
#define CT_KIND(x) FISICS_QUANTITY_KIND(x)
#define CT_ORIGIN(x) FISICS_PHYSICAL_ORIGIN(x)
#define CT_FORM(x) FISICS_ENERGY_FORM(x)
#else
#define CT_KIND(x)
#define CT_ORIGIN(x)
#define CT_FORM(x)
#endif
#include <math.h>
#define CT_IC CT_DIM(temperature / energy) CT_KIND("quantity.inverse_heat_capacity")
#define CT_P CT_DIM(energy / time) CT_KIND("quantity.power")
#define CT_DT CT_DIM(time) CT_KIND("quantity.duration")
#define CT_E CT_DIM(energy) CT_KIND("quantity.energy")
#define CT_C CT_DIM(energy / temperature) CT_KIND("quantity.heat_capacity")
#define CT_G CT_DIM(energy / time / temperature) CT_KIND("quantity.thermal_conductance")
#define CT_D CT_DIM(temperature) CT_KIND("quantity.temperature.difference")
#define CT_T                                                                                       \
    CT_DIM(temperature) CT_KIND("quantity.temperature.absolute") CT_ORIGIN("origin.kelvin.zero")
#define CT_RATE CT_DIM(temperature / time) CT_KIND("quantity.temperature_rate")
#define CT_INV CT_DIM(1 / time) CT_KIND("quantity.inverse_duration")
#define CT_R CT_DIM(1) CT_KIND("quantity.ratio")
#define CT_A CT_DIM(length ^ 2) CT_KIND("quantity.area")
#define CT_L CT_DIM(length) CT_KIND("quantity.geometric_length")
#define CT_V CT_DIM(length ^ 3) CT_KIND("quantity.volume")
#define CT_CV CT_DIM(energy / length ^ 3 / temperature) CT_KIND("quantity.volumetric_heat_capacity")
#define CT_K CT_DIM(energy / time / length / temperature) CT_KIND("quantity.thermal_conductivity")
#define CT_AR                                                                                      \
    CT_DIM(length ^ 2 * temperature * time / energy)                                               \
    CT_KIND("quantity.area_specific_thermal_resistance")
#define CT_H CT_DIM(energy / length ^ 3) CT_KIND("quantity.volumetric_enthalpy")
#define CT_CL CT_DIM(energy / temperature / length) CT_KIND("quantity.capacity_per_length")
#define CT_GL CT_DIM(energy / time / temperature * length) CT_KIND("quantity.conductance_length")
typedef struct {
    double joules CT_E;
} CtZeroKelvinEnergy;
typedef struct {
    double joules CT_E;
} CtMaterialEnergy;
typedef struct {
    double joules CT_E CT_FORM("energy.thermal");
} CtHeatTransfer;
/* Reference/profile restoration is declared, not inferred. Fixed material
 * correspondence remains a runtime caller obligation. Distinct records prevent
 * accidental interchange inside the adopted private boundary. */
static inline CtZeroKelvinEnergy ct_zero_store(double c CT_DIM(energy / temperature),
                                               double t CT_DIM(temperature)) {
    CtZeroKelvinEnergy e = {c * t};
    return e;
}
static inline double CT_T ct_zero_restore(CtZeroKelvinEnergy e,
                                          double c CT_DIM(energy / temperature)) {
    return e.joules / c;
}
static inline CtMaterialEnergy ct_material_store(double v CT_DIM(length ^ 3),
                                                 double h CT_DIM(energy / length ^ 3)) {
    CtMaterialEnergy e = {v * h};
    return e;
}
static inline CtHeatTransfer ct_heat_transfer(double raw) {
    CtHeatTransfer e = {raw};
    return e;
}
static inline double CT_C ct_capacity(double cv CT_CV, double a CT_A, double dx CT_L) {
    return cv * a * dx;
}
static inline double CT_V ct_volume(double a CT_A, double dx CT_L) { return a * dx; }
static inline double CT_C ct_diagonal(double c CT_C, double dt CT_DT, double left CT_G,
                                      double right CT_G) {
    return c + dt * (left + right);
}
static inline double CT_C ct_upper(double dt CT_DT, double g CT_G) { return -dt * g; }
static inline double CT_E ct_rhs(double dt CT_DT, double p CT_P, double gl CT_G, double left CT_T,
                                 double old CT_T, double gr CT_G, double right CT_T) {
    return dt * (p + gl * (left - old) + gr * (right - old));
}
static inline double CT_R ct_factor(double dt CT_DT, double g CT_G, double previous CT_C) {
    return (-dt * g) / previous;
}
static inline double CT_C ct_eliminate_c(double value CT_C, double factor CT_R, double upper CT_C) {
    return value - factor * upper;
}
static inline double CT_E ct_eliminate_e(double value CT_E, double factor CT_R, double rhs CT_E) {
    return value - factor * rhs;
}
static inline double CT_E ct_backsub(double rhs CT_E, double upper CT_C, double delta CT_D) {
    return rhs - upper * delta;
}
static inline double CT_D ct_increment(double value CT_E, double diagonal CT_C) {
    return value / diagonal;
}
static inline double CT_T ct_advance(double old CT_T, double delta CT_D) { return old + delta; }
static inline double CT_E ct_face(double dt CT_DT, double g CT_G, double left CT_T,
                                  double right CT_T) {
    return dt * g * (left - right);
}
static inline double CT_E ct_face_increment(double dt CT_DT, double g CT_G, double a CT_T,
                                            double b CT_T, double da CT_D, double db CT_D) {
    return dt * g * ((a - b) + (da - db));
}
static inline double CT_E ct_external(double p CT_P, double dt CT_DT) { return p * dt; }
static inline double CT_E ct_conservative(double old CT_E, double external CT_E, double left CT_E,
                                          double right CT_E) {
    return old + external + left - right;
}
static inline double CT_E ct_local_residual(double change CT_E, double external CT_E,
                                            double left CT_E, double right CT_E) {
    return change - external - left + right;
}
static inline double CT_E ct_budget(double change CT_E, double source CT_E, double sink CT_E,
                                    double left CT_E, double right CT_E) {
    return change - source + sink - left - right;
}
static inline double CT_R ct_fraction(double t CT_T, double lo CT_T, double hi CT_T) {
    return (t - lo) / (hi - lo);
}
static inline double CT_H ct_density(CtMaterialEnergy e, double v CT_V) { return e.joules / v; }
static inline double CT_H ct_enthalpy_increment(double old CT_H, double cv CT_CV,
                                                double increment CT_D) {
    return old + cv * increment;
}
static inline double CT_E ct_constitutive_residual(double v CT_V, double h CT_H, double e CT_E) {
    return v * h - e;
}
static inline double CT_E ct_material_rhs(double e CT_E, double v CT_V, double h CT_H,
                                          double dt CT_DT, double p CT_P, double gl CT_G,
                                          double left CT_T, double old CT_T, double gr CT_G,
                                          double right CT_T) {
    return e - v * h + dt * (p + gl * (left - old) + gr * (right - old));
}
static inline double CT_T ct_damped(double guess CT_T, double damping CT_R, double old CT_T,
                                    double delta CT_D) {
    return guess + damping * (old + delta - guess);
}
static inline double CT_P ct_exchange_power(double p CT_P, CtHeatTransfer q, double dt CT_DT) {
    return p + q.joules / dt;
}
static inline double CT_P ct_share_power(double p CT_P, double count CT_R) { return p / count; }
static inline double CT_P ct_remaining_power(double total CT_P, double allocated CT_P) {
    return total - allocated;
}
static inline double CT_DT ct_extremum(double ratio CT_R, double lambda CT_INV) {
    return -log(ratio) / lambda;
}
static inline double CT_G ct_face_conductance(double a CT_A, double dx0 CT_L, double k0 CT_K,
                                              double dx1 CT_L, double k1 CT_K) {
    double half CT_R = 0.5;
    return a / (half * dx0 / k0 + half * dx1 / k1);
}
static inline double CT_G ct_boundary_conductance(double a CT_A, double k CT_K, double dx CT_L) {
    double two CT_R = 2;
    return two * a * k / dx;
}
static inline double CT_AR ct_half_resistance(double dx CT_L, double k CT_K) {
    double half CT_R = 0.5;
    return half * dx / k;
}
static inline double CT_G ct_contact(double a CT_A, double left CT_AR, double right CT_AR,
                                     double contact CT_AR) {
    double r CT_AR = left + right + contact;
    return a / r;
}
static inline double CT_E ct_positive(double e CT_E) {
    double zero CT_E = 0;
    return fmax(e, zero);
}
static inline double CT_E ct_energy_scale(double old CT_E, double now CT_E, double external CT_E,
                                          double left CT_E, double right CT_E) {
    double one CT_E = 1;
    return one + fabs(old) + fabs(now) + fabs(external) + fabs(left) + fabs(right);
}
static inline double CT_H ct_enthalpy(double t CT_T, double lo CT_T, double hi CT_T,
                                      double cv0 CT_CV, double cv1 CT_CV) {
    double theta CT_D = t - lo;
    double f CT_R = theta / (hi - lo);
    double half CT_R = 0.5;
    return theta * (cv0 + half * f * (cv1 - cv0));
}
static inline double CT_CV ct_mix_cv(double f CT_R, double lo CT_CV, double hi CT_CV) {
    double one CT_R = 1;
    return (one - f) * lo + f * hi;
}
static inline double CT_K ct_mix_k(double f CT_R, double lo CT_K, double hi CT_K) {
    double one CT_R = 1;
    return (one - f) * lo + f * hi;
}
static inline double CT_C ct_apparent(double v CT_V, double cv0 CT_CV, double cv1 CT_CV) {
    double half CT_R = 0.5;
    return half * v * (cv0 + cv1);
}
static inline double CT_E ct_cycle_energy(double p CT_P, double dt CT_DT, double count CT_R) {
    double zero CT_P = 0;
    return fmax(p, zero) * dt * count;
}
static inline double CT_E ct_exchange(double c0 CT_C, double c1 CT_C, double g CT_G, double t0 CT_T,
                                      double t1 CT_T, double p0 CT_P, double p1 CT_P,
                                      double dt CT_DT) {
    double zero_g CT_G = 0;
    double zero_e CT_E = 0;
    if (g == zero_g)
        return zero_e;
    double one CT_R = 1;
    double half CT_R = 0.5;
    double sixth CT_R = -1.0 / 6;
    double fourth CT_R = 1.0 / 24;
    double divisor CT_R = 120;
    double cutoff CT_R = 1e-3;
    double ce CT_C = c0 / (one + c0 / c1);
    double z CT_R = g / ce * dt;
    double f CT_R = -expm1(-z);
    double h CT_R =
        z < cutoff ? z * (half + z * (sixth + z * (fourth - z / divisor))) : one - f / z;
    return ce * ((t1 - t0) * f + (p1 / c1 - p0 / c0) * dt * h);
}
typedef struct {
    double first CT_E;
    double second CT_E;
} CtPairDelta;
static inline void ct_pair_delta(double c0 CT_C, double c1 CT_C, double g CT_G, double t0 CT_T,
                                 double t1 CT_T, double p0 CT_P, double p1 CT_P, double dt CT_DT,
                                 CtPairDelta *out) {
    double one CT_R = 1;
    double w0 CT_R = c0 / (c0 + c1);
    double w1 CT_R = c1 / (c0 + c1);
    double ce CT_C = c0 / (one + c0 / c1);
    double lambda CT_INV = g / ce;
    double f CT_R = -expm1(-lambda * dt);
    double pair CT_E = ce * (t1 - t0) * f + (w1 * p0 - w0 * p1) * (f / lambda);
    out->first = w0 * (p0 + p1) * dt + pair;
    out->second = w1 * (p0 + p1) * dt - pair;
}
static inline double CT_INV ct_lambda(double g CT_G, double c0 CT_C, double c1 CT_C) {
    double one CT_R = 1;
    return g * (one / c0 + one / c1);
}
static inline double CT_RATE ct_slope(double p0 CT_P, double p1 CT_P, double c0 CT_C,
                                      double c1 CT_C) {
    return (p0 + p1) / (c0 + c1);
}
static inline double CT_RATE ct_initial_rate(double p CT_P, double g CT_G, double other CT_T,
                                             double t CT_T, double c CT_C) {
    return (p + g * (other - t)) / c;
}
static inline double CT_R ct_extremum_ratio(double slope CT_RATE, double b CT_RATE) {
    return -slope / b;
}
static inline double CT_E ct_change(double value CT_E, double old CT_E) { return value - old; }
static inline double CT_E ct_add_energy(double a CT_E, double b CT_E) { return a + b; }
static inline double CT_E ct_pair_residual(double d0 CT_E, double e0 CT_E, double d1 CT_E,
                                           double e1 CT_E) {
    return (d0 - e0) + (d1 - e1);
}
static inline double CT_T ct_midpoint(double lo CT_T, double hi CT_T) {
    double half CT_R = 0.5;
    return lo + (hi - lo) * half;
}
static inline double CT_E ct_two_body_scale(double e0 CT_E, double e1 CT_E, double r0 CT_E,
                                            double r1 CT_E, double p0 CT_E, double p1 CT_E,
                                            double q CT_E) {
    double one CT_E = 1;
    double two CT_R = 2;
    return one + fabs(e0) + fabs(e1) + fabs(r0) + fabs(r1) + fabs(p0) + fabs(p1) + two * fabs(q);
}
static inline double CT_C ct_receiver_capacity(double a CT_A, double dx CT_L, double cv CT_CV) {
    return a * dx * cv;
}
static inline double CT_E ct_receiver_change(double e CT_E, double c CT_C, double initial CT_T,
                                             double reference CT_T) {
    return e - c * (initial - reference);
}
#endif
