#include "core_thermal_material.h"
#include "core_thermal_physical.h"
#include <math.h>
#include <stddef.h>
static int bounded(double x,double lo,double hi){return isfinite(x)&&x>=lo&&x<=hi;}
static int valid(const CoreThermalMaterial *m) {
    return m&&bounded(m->min_k,0,1e6)&&bounded(m->max_k,0,1e6)&&m->max_k-m->min_k>=1e-6&&
        bounded(m->cv_min_j_per_m3_k,1e-6,1e12)&&bounded(m->cv_max_j_per_m3_k,1e-6,1e12)&&
        bounded(m->conductivity_min_w_per_m_k,1e-9,1e6)&&bounded(m->conductivity_max_w_per_m_k,1e-9,1e6);
}
static double enthalpy(const CoreThermalMaterial *m,double t) {
    return ct_enthalpy(t,m->min_k,m->max_k,m->cv_min_j_per_m3_k,m->cv_max_j_per_m3_k);
}
CoreThermalStatus core_thermal_material_evaluate(const CoreThermalMaterial *m,double t,CoreThermalProperties *out) {
    if(!out||!valid(m)||!bounded(t,m->min_k,m->max_k))return CORE_THERMAL_INVALID;
    double f=ct_fraction(t,m->min_k,m->max_k);
    CoreThermalProperties r={
        ct_mix_cv(f,m->cv_min_j_per_m3_k,m->cv_max_j_per_m3_k),
        ct_mix_k(f,m->conductivity_min_w_per_m_k,m->conductivity_max_w_per_m_k),
        enthalpy(m,t)};
    *out=r;return CORE_THERMAL_OK;
}
CoreThermalStatus core_thermal_material_invert(const CoreThermalMaterial *m,double h,double *out) {
    if(!out||!valid(m)||!isfinite(h)||h<0||h>enthalpy(m,m->max_k))return CORE_THERMAL_INVALID;
    double t;
    if(h==0)t=m->min_k;
    else if(h==enthalpy(m,m->max_k))t=m->max_k;
    else {
        double lo=m->min_k,hi=m->max_k;
        for(unsigned i=0;i<64;++i) {
            double mid=ct_midpoint(lo,hi);
            if(mid==lo||mid==hi)break;
            if(enthalpy(m,mid)<h)lo=mid;else hi=mid;
        }
        t=ct_midpoint(lo,hi);
    }
    *out=t;return CORE_THERMAL_OK;
}
CoreThermalStatus core_thermal_contact_conductance(double a,double left,double right,const CoreThermalContact *c,double *out) {
    if(!out||!c||!bounded(a,1e-12,1e6)||!bounded(left,0,1e18)||!bounded(right,0,1e18)||
       !bounded(c->resistance_m2_k_per_w,0,1e12))return CORE_THERMAL_INVALID;
    double r=left+right+c->resistance_m2_k_per_w;
    if(r<=0)return CORE_THERMAL_INVALID;
    *out=ct_contact(a,left,right,c->resistance_m2_k_per_w);return CORE_THERMAL_OK;
}
