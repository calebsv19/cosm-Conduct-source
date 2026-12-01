#include "app/app_internal.h"
#include "thermal_sim_version.h"

int thermal_sim_runtime_start(ThermalSimApp *app) {
    if (!app->session || !app->session->ready) return 1;
    app->session->running = true;
    return 0;
}

int thermal_sim_app_run_loop(ThermalSimApp *app) {
    if (!app->session || !app->session->running) return 1;
    /* One synchronous command; no simulation ticks or persistent service. */
    switch (app->command) {
    case THERMAL_SIM_HELP:
        fputs("Usage: thermal_sim [--help|--version|--capabilities|--headless-smoke]\n"
              "                   [--trace-lifecycle]\n"
              "       thermal_sim --two-body C0 C1 G T0 T1 P0 P1 DT STEPS [--trace-lifecycle]\n"
              "       thermal_sim --rod MODEL_FILE [--trace-lifecycle]\n"
              "       thermal_sim --material-rod MODEL_FILE [--trace-lifecycle]\n"
              "       thermal_sim --experiment-create MODEL RUN DOMAIN STEP_NUM STEP_DEN\n"
              "       thermal_sim --experiment-run RUN STOP_AFTER\n"
              "       thermal_sim --experiment-inspect RUN\n"
              "Units: capacities J/K, conductance W/K, temperatures K, powers W, DT seconds.\n"
              "C=[1e-6,1e12], G=[0,1e12], T=[0,1e6], |P|<=1e12, DT=[1e-9,1e9].\n"
              "STEPS integer 1..100000. Positive power enters a body. Decimal inputs only.\n"
              "No arguments prints help. --headless-smoke runs no model.\n"
              "Exit: 0 success, 1 runtime/output failure, 2 invalid arguments.\n", app->out);
        break;
    case THERMAL_SIM_VERSION:
        fprintf(app->out, "thermal_sim %s (TS4 development; unreleased)\n", THERMAL_SIM_VERSION_TEXT);
        break;
    case THERMAL_SIM_CAPABILITIES:
        fputs("profile=two-body-constant-v1\nmodels=two-body,rod-1d,layered-wall-1d,material-rod-1d\nthermal_solve=true\n"
              "persistence=true\ndurable_profile=material-rod-v1\nparticipant_energy_profile=cell-energy-j-v1\nexact_model_time=true\ngui=false\nshared_modules=core_thermal-0.3.0,core_sim-0.8.1\n", app->out);
        break;
    case THERMAL_SIM_CREATE:
        return thermal_sim_durable_create(app->durable_model,app->durable_run,app->durable_domain,app->durable_numerator,app->durable_denominator,app->out,app->err);
    case THERMAL_SIM_RUN:
        return thermal_sim_durable_run(app->durable_run,app->durable_stop,0,app->out,app->err);
    case THERMAL_SIM_INSPECT:
        return thermal_sim_durable_inspect(app->durable_run,app->out,app->err);
    case THERMAL_SIM_MATERIAL:
        return thermal_sim_material_run(&app->material, app->out, app->err);
    case THERMAL_SIM_ROD:
        return thermal_sim_rod_run(&app->rod, app->out, app->err);
    case THERMAL_SIM_TWO_BODY:
        return thermal_sim_experiment_run(&app->experiment, app->out, app->err);
    case THERMAL_SIM_SMOKE:
        fputs("status=ok profile=ts0-headless model=none numerical_steps=0\n", app->out);
        break;
    default: return 2;
    }
    return ferror(app->out) ? 1 : 0;
}
