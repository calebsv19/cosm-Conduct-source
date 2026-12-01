#include "core_thermal_material_rod.h"
#include "core_thermal_physical.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
static int bounded(double x,double lo,double hi){return isfinite(x)&&x>=lo&&x<=hi;}
static int geometry(const CoreThermalMaterialRod *m) {
    if(!m||m->count<1||m->count>CORE_THERMAL_ROD_MAX_CELLS||!bounded(m->area_m2,1e-12,1e6))return 0;
    for(unsigned i=0;i<m->count;++i) {
        CoreThermalProperties p;
        if(!bounded(m->width_m[i],1e-9,1e6)||
           core_thermal_material_evaluate(&m->material[i],m->material[i].min_k,&p))return 0;
    }
    for(unsigned i=0;i<=m->count;++i)
        if(!bounded(m->contact[i].resistance_m2_k_per_w,0,1e12))return 0;
    for(unsigned i=0;i<2;++i)
        if((m->end[i].kind!=CORE_THERMAL_INSULATED&&m->end[i].kind!=CORE_THERMAL_RESERVOIR)||
           !bounded(m->end[i].temperature_k,0,1e6))return 0;
    return 1;
}
static int invert_energy(const CoreThermalMaterial *m,double volume,double e,double *t) {
    CoreThermalProperties hi;
    if(core_thermal_material_evaluate(m,m->max_k,&hi)||!bounded(e,0,volume*hi.enthalpy_j_per_m3))return 0;
    /* E is validated against the actual volume-scaled range before division.
     * At the exact stored upper endpoint, return max without division roundoff. */
    if(e==volume*hi.enthalpy_j_per_m3){*t=m->max_k;return 1;}
    return !core_thermal_material_invert(m,fmin(ct_density((CtMaterialEnergy){e},volume),hi.enthalpy_j_per_m3),t);
}
CoreThermalStatus core_thermal_material_rod_init(const CoreThermalMaterialRod *m,const double *t,CoreThermalRodState *out) {
    if(!t||!out||!geometry(m))return CORE_THERMAL_INVALID;
    CoreThermalRodState s={0};s.count=m->count;
    for(unsigned i=0;i<m->count;++i) {
        CoreThermalProperties p;
        if(core_thermal_material_evaluate(&m->material[i],t[i],&p))return CORE_THERMAL_INVALID;
        s.energy_j[i]=ct_material_store(ct_volume(m->area_m2,m->width_m[i]),p.enthalpy_j_per_m3).joules;
    }
    *out=s;return CORE_THERMAL_OK;
}
static int coefficients(const CoreThermalMaterialRod *m,const double *t,CoreThermalProperties *p,double *g) {
    for(unsigned i=0;i<m->count;++i)
        if(core_thermal_material_evaluate(&m->material[i],t[i],&p[i]))return 0;
    double zero_resistance CT_AR=0;
    for(unsigned face=0;face<=m->count;++face) {
        if((face==0&&m->end[0].kind==CORE_THERMAL_INSULATED)||
           (face==m->count&&m->end[1].kind==CORE_THERMAL_INSULATED)){g[face]=0;continue;}
        double left=face?ct_half_resistance(m->width_m[face-1],p[face-1].conductivity_w_per_m_k):zero_resistance;
        double right=face<m->count?ct_half_resistance(m->width_m[face],p[face].conductivity_w_per_m_k):zero_resistance;
        if(core_thermal_contact_conductance(m->area_m2,left,right,&m->contact[face],&g[face]))return 0;
    }
    return 1;
}
CoreThermalStatus core_thermal_material_rod_step(const CoreThermalMaterialRod *m,const CoreThermalRodState *s,
    const double *power,double dt,CoreThermalMaterialRodStep *out) {
    if(!s||!power||!out||!bounded(dt,1e-9,1e9)||!geometry(m)||s->count!=m->count)return CORE_THERMAL_INVALID;
    double old[CORE_THERMAL_ROD_MAX_CELLS] CT_T; double guess[CORE_THERMAL_ROD_MAX_CELLS] CT_T; double volume[CORE_THERMAL_ROD_MAX_CELLS] CT_V;
    double zero_increment CT_D=0; double increment[CORE_THERMAL_ROD_MAX_CELLS] CT_D={0};
    CoreThermalProperties old_p[CORE_THERMAL_ROD_MAX_CELLS];int constant=1;
    for(unsigned i=0;i<m->count;++i) {
        volume[i]=ct_volume(m->area_m2,m->width_m[i]);
        if(!bounded(power[i],-1e12,1e12)||!invert_energy(&m->material[i],volume[i],s->energy_j[i],&old[i]))return CORE_THERMAL_INVALID;
        guess[i]=old[i];
        if(core_thermal_material_evaluate(&m->material[i],old[i],&old_p[i]))return CORE_THERMAL_INVALID;
        if(m->material[i].cv_min_j_per_m3_k!=m->material[i].cv_max_j_per_m3_k||
           m->material[i].conductivity_min_w_per_m_k!=m->material[i].conductivity_max_w_per_m_k)constant=0;
    }
    for(unsigned iteration=1;iteration<=CORE_THERMAL_MATERIAL_MAX_ITERATIONS;++iteration) {
        CoreThermalProperties p[CORE_THERMAL_ROD_MAX_CELLS];double g[CORE_THERMAL_ROD_MAX_CELLS+1] CT_G;
        if(!coefficients(m,guess,p,g))return CORE_THERMAL_RANGE;
        CoreThermalMaterialRodStep candidate={0};CoreThermalRodStep *r=&candidate.result;
        r->state.count=m->count;candidate.iterations=iteration;
        for(unsigned face=0;face<=m->count;++face) {
            double left=face?guess[face-1]:m->end[0].temperature_k;
            double right=face<m->count?guess[face]:m->end[1].temperature_k;
            /* Constant-law increments retain the small solved temperature differences.
             * Forming old+delta first loses low bits at large absolute K; high
             * conductance then amplifies that rounding into an inconsistent E. */
            if(constant){double a=face?old[face-1]:m->end[0].temperature_k,b=face<m->count?old[face]:m->end[1].temperature_k;double da=face?increment[face-1]:zero_increment,db=face<m->count?increment[face]:zero_increment;r->face_transfer_j[face]=ct_face_increment(dt,g[face],a,b,da,db);}
            else r->face_transfer_j[face]=ct_face(dt,g[face],left,right);
        }
        /* A constant-law candidate must be solved before convergence can be
         * tested. An absolute residual can admit sub-tolerance forcing at the
         * unchanged initial guess, conserving total energy but losing transfer. */
        int converged=!constant||iteration>1;double scale=1;
        for(unsigned i=0;i<m->count;++i) {
            double external=ct_external(power[i],dt);
            r->state.energy_j[i]=ct_conservative(s->energy_j[i],external,r->face_transfer_j[i],r->face_transfer_j[i+1]);
            /* A constant-law increment retains energy information below one
             * absolute-temperature ULP. Match the same enthalpy linearization
             * used by the solve; keep the conservative candidate authoritative. */
            double enthalpy=constant?ct_enthalpy_increment(old_p[i].enthalpy_j_per_m3,old_p[i].capacity_j_per_m3_k,increment[i]):p[i].enthalpy_j_per_m3;
            double residual=ct_constitutive_residual(volume[i],enthalpy,r->state.energy_j[i]);
            double local=ct_energy_scale(s->energy_j[i],r->state.energy_j[i],external,r->face_transfer_j[i],r->face_transfer_j[i+1]);scale+=local;
            if(!isfinite(residual)||fabs(residual)>4096*DBL_EPSILON*local||
               !invert_energy(&m->material[i],volume[i],r->state.energy_j[i],&r->temperature_k[i])||
               fabs(r->temperature_k[i]-guess[i])>1e-8)converged=0;
            r->source_j+=ct_positive(external);r->sink_j+=ct_positive(-external);
            r->stored_change_j+=r->state.energy_j[i]-s->energy_j[i];
        }
        if(converged) {
            CoreThermalProperties final_p[CORE_THERMAL_ROD_MAX_CELLS];
            double final_g[CORE_THERMAL_ROD_MAX_CELLS+1] CT_G;
            if(!coefficients(m,r->temperature_k,final_p,final_g))return CORE_THERMAL_RANGE;
            for(unsigned face=0;face<=m->count;++face) {
                double left=face?r->temperature_k[face-1]:m->end[0].temperature_k;
                double right=face<m->count?r->temperature_k[face]:m->end[1].temperature_k;
                double actual=ct_face(dt,final_g[face],left,right);
                double local=1+fabs(actual)+fabs(r->face_transfer_j[face]);
                if(face)local+=fabs(s->energy_j[face-1])+fabs(r->state.energy_j[face-1]);
                if(face<m->count)local+=fabs(s->energy_j[face])+fabs(r->state.energy_j[face]);
                if(!isfinite(actual)||fabs(actual-r->face_transfer_j[face])>4096*DBL_EPSILON*local)converged=0;
            }
        }
        if(converged) {
            r->boundary_into_j[0]=r->face_transfer_j[0];r->boundary_into_j[1]=-r->face_transfer_j[m->count];
            r->balance_residual_j=ct_budget(r->stored_change_j,r->source_j,r->sink_j,r->boundary_into_j[0],r->boundary_into_j[1]);
            if(!isfinite(r->balance_residual_j)||fabs(r->balance_residual_j)>4096*DBL_EPSILON*scale)return CORE_THERMAL_RANGE;
            *out=candidate;return CORE_THERMAL_OK;
        }
        double zero_capacity CT_C=0; double diagonal[CORE_THERMAL_ROD_MAX_CELLS] CT_C; double upper[CORE_THERMAL_ROD_MAX_CELLS] CT_C;
        double rhs[CORE_THERMAL_ROD_MAX_CELLS] CT_E; double delta[CORE_THERMAL_ROD_MAX_CELLS] CT_D;
        for(unsigned i=0;i<m->count;++i) {
            double apparent=ct_apparent(volume[i],old_p[i].capacity_j_per_m3_k,p[i].capacity_j_per_m3_k);
            diagonal[i]=ct_diagonal(apparent,dt,g[i],g[i+1]);upper[i]=ct_upper(dt,g[i+1]);
            double left=i?old[i-1]:m->end[0].temperature_k;
            double right=i+1<m->count?old[i+1]:m->end[1].temperature_k;
            rhs[i]=ct_material_rhs(s->energy_j[i],volume[i],old_p[i].enthalpy_j_per_m3,dt,power[i],g[i],left,old[i],g[i+1],right);
            if(i) {double factor CT_R=ct_factor(dt,g[i],diagonal[i-1]);diagonal[i]=ct_eliminate_c(diagonal[i],factor,upper[i-1]);rhs[i]=ct_eliminate_e(rhs[i],factor,rhs[i-1]);}
            if(!isfinite(diagonal[i])||diagonal[i]<=zero_capacity||!isfinite(rhs[i]))return CORE_THERMAL_RANGE;
        }
        for(unsigned i=m->count;i-->0;) {
            double value CT_E=rhs[i];if(i+1<m->count)value=ct_backsub(value,upper[i],delta[i+1]);
            delta[i]=ct_increment(value,diagonal[i]);if(!isfinite(delta[i]))return CORE_THERMAL_RANGE;
        }
        double damping=constant?1:0.5;
        int admitted=0;
        for(unsigned trial=0;trial<40;++trial) {
            admitted=1;
            for(unsigned i=0;i<m->count;++i) {
                double t=ct_damped(guess[i],damping,old[i],delta[i]);
                if(!bounded(t,m->material[i].min_k,m->material[i].max_k)){admitted=0;break;}
            }
            if(admitted)break;
            damping*=0.5;
        }
        if(!admitted)return CORE_THERMAL_RANGE;
        for(unsigned i=0;i<m->count;++i){guess[i]=ct_damped(guess[i],damping,old[i],delta[i]);if(constant)increment[i]=delta[i];}
    }
    return CORE_THERMAL_NOT_CONVERGED;
}
