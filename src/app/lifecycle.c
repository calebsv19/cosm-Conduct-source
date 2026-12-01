#include "thermal_sim/app.h"
#include "app_internal.h"
#include <stdlib.h>

int thermal_sim_app_state_seed(ThermalSimApp *app) {
    app->session = calloc(1, sizeof(*app->session));
    return app->session ? 0 : 1;
}

int thermal_sim_app_subsystems_init(ThermalSimApp *app) {
    if (!app->session) return 1;
    app->session->ready = true;
    return 0;
}

void thermal_sim_app_shutdown(ThermalSimApp *app) {
    if (app->session) {
        app->session->running = false;
        app->session->ready = false;
        free(app->session);
        app->session = NULL;
    }
}

int thermal_sim_app_execute(ThermalSimApp *app, int argc, char **argv,
                            unsigned fail_after_stage) {
    const char *names[] = {"bootstrap", "config_load", "state_seed",
        "subsystems_init", "runtime_start", "run_loop"};
    int (*stages[])(ThermalSimApp *) = {thermal_sim_app_config_load,
        thermal_sim_app_state_seed, thermal_sim_app_subsystems_init,
        thermal_sim_runtime_start, thermal_sim_app_run_loop};
    int status = thermal_sim_app_bootstrap(app, argc, argv);
    unsigned stage = 0;
    for (;;) {
        if (app->trace) fprintf(app->err, "stage=%s\n", names[stage]);
        if (status != 0) break;
        if (fail_after_stage == stage + 1) { status = 1; break; }
        if (++stage == 6) break;
        status = stages[stage - 1](app);
    }
    if (status != 0)
        fprintf(app->err, "thermal_sim: %s at %s\n",
                status == 2 ? "invalid arguments; use --help" : "execution failed",
                names[stage]);
    if (app->trace) fputs("stage=shutdown\n", app->err);
    thermal_sim_app_shutdown(app);
    if (fflush(app->out) != 0 || ferror(app->out)) status = 1;
    if (fflush(app->err) != 0 || ferror(app->err)) status = 1;
    return status;
}

int thermal_sim_app_main(int argc, char **argv) {
    ThermalSimApp app = {0};
    app.out = stdout;
    app.err = stderr;
    return thermal_sim_app_execute(&app, argc, argv, 0);
}
