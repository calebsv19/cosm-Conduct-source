#include "experiment.h"
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int number(const char *text, double *out) {
    /* Decimal/scientific syntax only: strtod's hex/NaN/whitespace aliases reject. */
    if (!text[0] || strspn(text,"0123456789+-.eE") != strlen(text)) return 0;
    char *end;
    errno=0;
    double value=strtod(text,&end);
    if (errno || end==text || *end || !isfinite(value)) return 0;
    *out=value;
    return 1;
}

int thermal_sim_experiment_parse(ThermalSimExperiment *out, char **values) {
    double v[8];
    for (unsigned i=0;i<8;++i) if (!number(values[i],&v[i])) return 2;
    if (!values[8][0] || strspn(values[8],"0123456789") != strlen(values[8])) return 2;
    errno=0;
    char *end;
    unsigned long steps=strtoul(values[8],&end,10);
    if (errno || *end || steps<1 || steps>100000) return 2;
    ThermalSimExperiment candidate={{{v[0],v[1]},v[2]}, {v[3],v[4]},
                                    {v[5],v[6]},v[7],(unsigned)steps};
    CoreThermalState state;
    if (core_thermal_init(&candidate.model,candidate.initial_k,&state)!=CORE_THERMAL_OK ||
        fabs(v[5])>1e12 || fabs(v[6])>1e12 || v[7]<1e-9 || v[7]>1e9) return 2;
    *out=candidate;
    return 0;
}

int thermal_sim_experiment_run(const ThermalSimExperiment *e, FILE *out, FILE *err) {
    CoreThermalState state;
    if (core_thermal_init(&e->model,e->initial_k,&state)!=CORE_THERMAL_OK) return 1;
    CoreThermalState initial=state;
    double exchange=0, external[2]={0,0};
    for (unsigned step=0;step<e->steps;++step) {
        CoreThermalStep candidate;
        CoreThermalStatus status=core_thermal_step(&e->model,&state,e->power_w,e->dt_s,&candidate);
        if (status!=CORE_THERMAL_OK) {
            fprintf(err,"two-body: rejected step %u (core status %d); accepted_steps=%u; no result published\n",
                    step+1,status,step);
            return 1;
        }
        state=candidate.state;
        exchange+=candidate.transfer_into_0_j;
        for (int i=0;i<2;++i) external[i]+=candidate.external_j[i];
    }
    double delta[2]={state.energy_j[0]-initial.energy_j[0],state.energy_j[1]-initial.energy_j[1]};
    double source=fmax(external[0],0)+fmax(external[1],0);
    double sink=fmax(-external[0],0)+fmax(-external[1],0);
    fprintf(out,"status=ok\nprofile=two-body-constant-v1\nmethod=exact-linear\nsteps=%u\n"
                "dt_s=%.17g\nelapsed_s=%.17g\nconductance_w_per_k=%.17g\n",
            e->steps,e->dt_s,e->dt_s*e->steps,e->model.conductance_w_per_k);
    for (int i=0;i<2;++i) {
        fprintf(out,"body%d_capacity_j_per_k=%.17g\nbody%d_power_w=%.17g\n"
                    "body%d_initial_k=%.17g\nbody%d_final_k=%.17g\n"
                    "body%d_initial_j=%.17g\nbody%d_final_j=%.17g\n"
                    "body%d_external_j=%.17g\nbody%d_exchange_j=%.17g\n",
                i,e->model.capacity_j_per_k[i],i,e->power_w[i],i,e->initial_k[i],
                i,state.energy_j[i]/e->model.capacity_j_per_k[i],i,initial.energy_j[i],
                i,state.energy_j[i],i,external[i],i,i ? -exchange : exchange);
    }
    fprintf(out,"source_j=%.17g\nsink_j=%.17g\nboundary_exchange_j=0\n"
                "stored_change_j=%.17g\nbalance_residual_j=%.17g\n",
            source,sink,delta[0]+delta[1],(delta[0]-external[0])+(delta[1]-external[1]));
    return ferror(out) ? 1 : 0;
}
