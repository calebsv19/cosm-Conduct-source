#include "app_internal.h"
#include <string.h>
#include <stdlib.h>
#include <errno.h>
static int unsigned_value(const char *text,uint64_t *out) {
    if(!*text||strspn(text,"0123456789")!=strlen(text))return 0;
    errno=0;char *end;unsigned long long value=strtoull(text,&end,10);
    if(errno||*end||value>UINT64_MAX)return 0;
    *out=(uint64_t)value;return 1;
}


int thermal_sim_app_bootstrap(ThermalSimApp *app, int argc, char **argv) {
    bool selected = false;
    app->command = THERMAL_SIM_HELP;
    for (int i = 1; i < argc; ++i) {
        ThermalSimCommand command;
        if (strcmp(argv[i], "--trace-lifecycle") == 0) {
            if (app->trace) return 2;
            app->trace = true;
            continue;
        }
        if (strcmp(argv[i], "--experiment-create") == 0) {
            if(selected||argc-i-1<5)return 2;
            app->durable_model=argv[++i];app->durable_run=argv[++i];
            if(!unsigned_value(argv[++i],&app->durable_domain)||!unsigned_value(argv[++i],&app->durable_numerator)||
               !unsigned_value(argv[++i],&app->durable_denominator))return 2;
            selected=true;app->command=THERMAL_SIM_CREATE;continue;
        }
        if (strcmp(argv[i], "--experiment-run") == 0) {
            if(selected||argc-i-1<2)return 2;
            app->durable_run=argv[++i];
            if(!unsigned_value(argv[++i],&app->durable_stop)||app->durable_stop>100000)return 2;
            selected=true;app->command=THERMAL_SIM_RUN;continue;
        }
        if (strcmp(argv[i], "--experiment-inspect") == 0) {
            if(selected||argc-i-1<1)return 2;
            app->durable_run=argv[++i];selected=true;app->command=THERMAL_SIM_INSPECT;continue;
        }
        if (strcmp(argv[i], "--material-rod") == 0) {
            if (selected || argc-i-1 < 1) return 2;
            if (thermal_sim_material_load(argv[++i], &app->material)) return 2;
            selected = true;
            app->command = THERMAL_SIM_MATERIAL;
            continue;
        }
        if (strcmp(argv[i], "--rod") == 0) {
            if (selected || argc-i-1 < 1) return 2;
            if (thermal_sim_rod_load(argv[++i], &app->rod)) return 2;
            selected = true;
            app->command = THERMAL_SIM_ROD;
            continue;
        }
        if (strcmp(argv[i], "--two-body") == 0) {
            if (selected || argc-i-1 < 9) return 2;
            if (thermal_sim_experiment_parse(&app->experiment, &argv[i+1])) return 2;
            selected = true;
            app->command = THERMAL_SIM_TWO_BODY;
            i += 9;
            continue;
        }
        if (strcmp(argv[i], "--help") == 0) command = THERMAL_SIM_HELP;
        else if (strcmp(argv[i], "--version") == 0) command = THERMAL_SIM_VERSION;
        else if (strcmp(argv[i], "--capabilities") == 0) command = THERMAL_SIM_CAPABILITIES;
        else if (strcmp(argv[i], "--headless-smoke") == 0) command = THERMAL_SIM_SMOKE;
        else return 2;
        if (selected) return 2;
        selected = true;
        app->command = command;
    }
    return 0;
}

int thermal_sim_app_config_load(ThermalSimApp *app) {
    /* All configuration comes from explicitly admitted CLI arguments. */
    return app->command >= THERMAL_SIM_HELP && app->command <= THERMAL_SIM_INSPECT ? 0 : 2;
}
