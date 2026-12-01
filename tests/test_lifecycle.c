#include "app/app_internal.h"
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

int main(void) {
    const char *names[] = {"bootstrap", "config_load", "state_seed",
        "subsystems_init", "runtime_start", "run_loop"};
    char *args[] = {"thermal_sim", "--headless-smoke", "--trace-lifecycle"};
    for (unsigned failure = 0; failure <= 6; ++failure) {
        ThermalSimApp app = {0};
        app.out = tmpfile();
        app.err = tmpfile();
        CHECK(app.out && app.err);
        CHECK(thermal_sim_app_execute(&app, 3, args, failure) == (failure ? 1 : 0));
        CHECK(app.session == NULL);
        thermal_sim_app_shutdown(&app); /* Repeat teardown must be harmless. */
        CHECK(app.session == NULL);
        rewind(app.err);
        char line[256], expected[64];
        unsigned stages = failure ? failure : 6;
        for (unsigned i = 0; i < stages; ++i) {
            CHECK(fgets(line, sizeof(line), app.err) != NULL);
            snprintf(expected, sizeof(expected), "stage=%s\n", names[i]);
            CHECK(strcmp(line, expected) == 0);
        }
        if (failure) {
            CHECK(fgets(line, sizeof(line), app.err) != NULL);
            CHECK(strstr(line, "execution failed") != NULL);
        }
        CHECK(fgets(line, sizeof(line), app.err) != NULL);
        CHECK(strcmp(line, "stage=shutdown\n") == 0);
        CHECK(fgets(line, sizeof(line), app.err) == NULL);
        fclose(app.out);
        fclose(app.err);
    }
    puts("PASS lifecycle: success + 6 interrupted stages; order, release, repeated shutdown");
    return 0;
}
