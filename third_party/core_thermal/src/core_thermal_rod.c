#include "core_thermal_rod.h"
#include "core_thermal_physical.h"
#include <float.h>
#include <math.h>
#include <stddef.h>

static int within(double x,double lo,double hi) { return isfinite(x)&&x>=lo&&x<=hi; }
static int geometry(const CoreThermalRod *m,double *capacity,double *g) {
    if (!m||m->count<1||m->count>CORE_THERMAL_ROD_MAX_CELLS||
        !within(m->area_m2,1e-12,1e6)) return 0;
    for (unsigned i=0;i<m->count;++i) {
        if (!within(m->width_m[i],1e-9,1e6)||
            !within(m->conductivity_w_per_m_k[i],1e-9,1e6)||
            !within(m->capacity_j_per_m3_k[i],1e-6,1e12)) return 0;
        capacity[i]=ct_capacity(m->capacity_j_per_m3_k[i],m->area_m2,m->width_m[i]);
        if (i) g[i]=ct_face_conductance(m->area_m2,m->width_m[i-1],m->conductivity_w_per_m_k[i-1],m->width_m[i],m->conductivity_w_per_m_k[i]);
    }
    double zero_conductance CT_G=0;
    for (unsigned j=0;j<2;++j) {
        if ((m->end[j].kind!=CORE_THERMAL_INSULATED&&m->end[j].kind!=CORE_THERMAL_RESERVOIR)||
            !within(m->end[j].temperature_k,0,1e6)) return 0;
        unsigned i=j?m->count-1:0;
        g[j?m->count:0]=m->end[j].kind==CORE_THERMAL_INSULATED?zero_conductance:
            ct_boundary_conductance(m->area_m2,m->conductivity_w_per_m_k[i],m->width_m[i]);
    }
    return 1;
}

CoreThermalStatus core_thermal_rod_init(const CoreThermalRod *m,
    const double *temperature,CoreThermalRodState *out) {
    double c[CORE_THERMAL_ROD_MAX_CELLS] CT_C; double g[CORE_THERMAL_ROD_MAX_CELLS+1] CT_G;
    if (!temperature||!out||!geometry(m,c,g)) return CORE_THERMAL_INVALID;
    CoreThermalRodState candidate={0}; candidate.count=m->count;
    for (unsigned i=0;i<m->count;++i) {
        if (!within(temperature[i],0,1e6)) return CORE_THERMAL_INVALID;
        candidate.energy_j[i]=ct_zero_store(c[i],temperature[i]).joules;
    }
    *out=candidate;
    return CORE_THERMAL_OK;
}

CoreThermalStatus core_thermal_rod_step(const CoreThermalRod *m,
    const CoreThermalRodState *s,const double *power,double dt,CoreThermalRodStep *out) {
    double c[CORE_THERMAL_ROD_MAX_CELLS] CT_C; double g[CORE_THERMAL_ROD_MAX_CELLS+1] CT_G;
    double zero_capacity CT_C=0; double diagonal[CORE_THERMAL_ROD_MAX_CELLS] CT_C; double rhs[CORE_THERMAL_ROD_MAX_CELLS] CT_E;
    double upper[CORE_THERMAL_ROD_MAX_CELLS] CT_C;
    double old_temperature[CORE_THERMAL_ROD_MAX_CELLS] CT_T; double increment[CORE_THERMAL_ROD_MAX_CELLS] CT_D;
    if (!s||!power||!out||!within(dt,1e-9,1e9)||!geometry(m,c,g)||s->count!=m->count)
        return CORE_THERMAL_INVALID;
    CoreThermalRodStep result={0};result.state.count=m->count;
    for (unsigned i=0;i<m->count;++i) {
        old_temperature[i]=ct_zero_restore((CtZeroKelvinEnergy){s->energy_j[i]},c[i]);
        if (!within(old_temperature[i],0,1e6)||!within(power[i],-1e12,1e12))
            return CORE_THERMAL_INVALID;
    }
    for (unsigned i=0;i<m->count;++i) {
        diagonal[i]=ct_diagonal(c[i],dt,g[i],g[i+1]);
        upper[i]=ct_upper(dt,g[i+1]);
        double left=i?old_temperature[i-1]:m->end[0].temperature_k;
        double right=i+1<m->count?old_temperature[i+1]:m->end[1].temperature_k;
        /* Solve increments so a balanced uniform state has exactly zero RHS,
         * rather than subtracting large absolute-temperature diffusion terms. */
        rhs[i]=ct_rhs(dt,power[i],g[i],left,old_temperature[i],g[i+1],right);
    }
    /* Positive capacities make the implicit diffusion matrix an M-matrix.
     * Reject pivots that lose that numerical property; no partial publication. */
    for (unsigned i=0;i<m->count;++i) {
        if (i) {
            double factor CT_R=ct_factor(dt,g[i],diagonal[i-1]);
            diagonal[i]=ct_eliminate_c(diagonal[i],factor,upper[i-1]);
            rhs[i]=ct_eliminate_e(rhs[i],factor,rhs[i-1]);
        }
        if (!isfinite(diagonal[i])||diagonal[i]<=zero_capacity||!isfinite(rhs[i])) return CORE_THERMAL_RANGE;
    }
    for (unsigned i=m->count;i-->0;) {
        double value CT_E=rhs[i];
        if (i+1<m->count) value=ct_backsub(value,upper[i],increment[i+1]);
        increment[i]=ct_increment(value,diagonal[i]);
        result.temperature_k[i]=ct_advance(old_temperature[i],increment[i]);
        if (!within(result.temperature_k[i],0,1e6)) return CORE_THERMAL_RANGE;
        result.state.energy_j[i]=ct_zero_store(c[i],result.temperature_k[i]).joules;
    }
    for (unsigned face=0;face<=m->count;++face) {
        double left=face?result.temperature_k[face-1]:m->end[0].temperature_k;
        double right=face<m->count?result.temperature_k[face]:m->end[1].temperature_k;
        result.face_transfer_j[face]=ct_face(dt,g[face],left,right);
    }
    result.boundary_into_j[0]=result.face_transfer_j[0];
    result.boundary_into_j[1]=-result.face_transfer_j[m->count];
    double scale=1;
    for (unsigned i=0;i<m->count;++i) {
        double external=ct_external(power[i],dt),change=result.state.energy_j[i]-s->energy_j[i];
        double residual=ct_local_residual(change,external,result.face_transfer_j[i],result.face_transfer_j[i+1]);
        double local=ct_energy_scale(s->energy_j[i],result.state.energy_j[i],external,result.face_transfer_j[i],result.face_transfer_j[i+1]);
        if (!isfinite(residual)||fabs(residual)>2048*DBL_EPSILON*local) return CORE_THERMAL_RANGE;
        result.source_j+=ct_positive(external);result.sink_j+=ct_positive(-external);
        result.stored_change_j+=change;scale+=local;
    }
    result.balance_residual_j=ct_budget(result.stored_change_j,result.source_j,result.sink_j,result.boundary_into_j[0],result.boundary_into_j[1]);
    if (!isfinite(result.balance_residual_j)||fabs(result.balance_residual_j)>2048*DBL_EPSILON*scale)
        return CORE_THERMAL_RANGE;
    *out=result;
    return CORE_THERMAL_OK;
}
