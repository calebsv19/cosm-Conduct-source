.DEFAULT_GOAL := build
CC = cc
PYTHON ?= python3
BUILD_DIR ?= build/local
DEPS_DIR ?= build/dependencies
export CONDUCT_DEPS_DIR := $(abspath $(DEPS_DIR))
SHARED_ROOT := $(CONDUCT_DEPS_DIR)/shared
THERMAL_CORE := $(CURDIR)/third_party/core_thermal
SIM_CORE := $(SHARED_ROOT)/core/core_sim
LDLIBS += -lm
export PYTHONDONTWRITEBYTECODE := 1
CPPFLAGS += -DTHERMAL_REPORT_TOOL=\"$(CURDIR)/tools/receiver_report_attachment.py\" -DTHERMAL_STUDY_TOOL=\"$(CURDIR)/tools/heated_study.py\" -DTHERMAL_STUDY_NATIVE=\"$(abspath $(BUILD_DIR))/bin/thermal_assembly_agent\" -DTHERMAL_STUDY_STRUCTURAL=\"$(STRUCTURAL_NATIVE)\" -DTHERMAL_HEATED_PYTHON=\"$(shell command -v $(PYTHON))\" -DTHERMAL_HEATED_TOOL=\"$(CURDIR)/tools/heated_member.py\" -I$(SHARED_ROOT)/shape/external/cjson  -I$(SIM_CORE)/include -I$(THERMAL_CORE)/include -Iinclude -Isrc -I$(BUILD_DIR)/generated -include $(CURDIR)/src/runtime/portable_paths.h
CFLAGS ?= -O2 -g
CFLAGS += -ffp-contract=off -std=c11 -Wall -Wextra -Wpedantic -Werror -MMD -MP
APP_SOURCES := src/app/commands.c src/app/lifecycle.c src/runtime/runtime.c src/app/experiment.c src/app/rod_experiment.c src/app/material_experiment.c src/experiment/participant.c src/experiment/checkpoint.c src/experiment/store.c src/experiment/durable.c
APP_OBJECTS := $(APP_SOURCES:%.c=$(BUILD_DIR)/obj/%.o) $(BUILD_DIR)/obj/core_thermal.o $(BUILD_DIR)/obj/core_thermal_rod.o $(BUILD_DIR)/obj/core_thermal_material.o $(BUILD_DIR)/obj/core_thermal_material_rod.o $(BUILD_DIR)/obj/core_sim_time.o $(BUILD_DIR)/obj/core_sim_schedule.o $(BUILD_DIR)/obj/core_sim_exchange.o
BIN := $(BUILD_DIR)/bin/thermal_sim
TEST_BIN := $(BUILD_DIR)/tests/test_lifecycle
ENGINE_HEADER := $(BUILD_DIR)/generated/thermal_sim_engine.h
ENGINE_INPUTS := tools/esp_import.py tools/electrical_identity.py tools/heated_study.py tools/heated_member.py tools/electrical_heat.py $(wildcard src/assembly/*.c src/assembly/*.h) $(SHARED_ROOT)/shape/external/cjson/cJSON.c $(SHARED_ROOT)/shape/external/cjson/cJSON.h  $(wildcard src/coupling/*.c src/coupling/*.h)  $(wildcard src/ui/*.c src/ui/*.h src/workbench/*.c src/workbench/*.h src/desktop/*.c src/desktop/*.m)  $(APP_SOURCES) src/main.c $(wildcard include/thermal_sim/*.h src/app/*.h src/experiment/*.h $(THERMAL_CORE)/src/*.c $(THERMAL_CORE)/include/*.h) $(SIM_CORE)/src/core_sim_time.c $(SIM_CORE)/src/core_sim_schedule.c $(SIM_CORE)/src/core_sim_exchange.c $(SIM_CORE)/include/core_sim_time.h $(SIM_CORE)/include/core_sim_schedule.h $(SIM_CORE)/include/core_sim_exchange.h $(SIM_CORE)/VERSION $(THERMAL_CORE)/VERSION
VERSION_HEADER := $(BUILD_DIR)/generated/thermal_sim_version.h

.PHONY: build run test run-headless-smoke clean prepare run-two-body
prepare:
	$(PYTHON) scripts/prepare_dependencies.py --verify --output "$(CONDUCT_DEPS_DIR)"
	$(PYTHON) scripts/build_root.py prepare "$(BUILD_DIR)"
$(VERSION_HEADER): VERSION scripts/build_root.py | prepare
	$(PYTHON) scripts/build_root.py version "$(BUILD_DIR)"
$(ENGINE_HEADER): $(ENGINE_INPUTS) Makefile scripts/engine_identity.py config/semantic_engine_baseline.json | prepare
	THERMAL_ID_CC='$(CC)' THERMAL_ID_CPPFLAGS='$(CPPFLAGS)' THERMAL_ID_CFLAGS='$(CFLAGS)' THERMAL_ID_LDFLAGS='$(LDFLAGS)' THERMAL_ID_LDLIBS='$(LDLIBS)' $(PYTHON) scripts/engine_identity.py "$(BUILD_DIR)" "$(SHARED_ROOT)" "$(THERMAL_CORE)"
$(BUILD_DIR)/obj/%.o: %.c $(VERSION_HEADER) $(ENGINE_HEADER) Makefile | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/obj/core_thermal.o: $(THERMAL_CORE)/src/core_thermal.c $(THERMAL_CORE)/include/core_thermal.h Makefile | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/obj/core_thermal_rod.o: $(THERMAL_CORE)/src/core_thermal_rod.c $(THERMAL_CORE)/include/core_thermal_rod.h Makefile | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/obj/core_thermal_material.o: $(THERMAL_CORE)/src/core_thermal_material.c $(THERMAL_CORE)/include/core_thermal_material.h Makefile | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/obj/core_thermal_material_rod.o: $(THERMAL_CORE)/src/core_thermal_material_rod.c $(THERMAL_CORE)/include/core_thermal_material_rod.h Makefile | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/obj/core_sim_%.o: $(SIM_CORE)/src/core_sim_%.c Makefile | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/tests/test_participant: $(APP_OBJECTS) $(BUILD_DIR)/obj/tests/test_participant.o | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BUILD_DIR)/tests/test_durable_fault: $(APP_OBJECTS) $(BUILD_DIR)/obj/tests/test_durable_fault.o | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(BIN): $(APP_OBJECTS) $(BUILD_DIR)/obj/src/main.o | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
$(TEST_BIN): $(APP_OBJECTS) $(BUILD_DIR)/obj/tests/test_lifecycle.o | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
build: $(BIN)
run: build
	"$(BIN)" --help
run-headless-smoke: build
	"$(BIN)" --headless-smoke --trace-lifecycle
run-two-body: build
	"$(BIN)" --two-body 100 200 10 400 300 0 0 1 100
run-rod: build
	"$(BIN)" --rod tests/fixtures/layered_wall.rod
run-material: build
	"$(BIN)" --material-rod tests/fixtures/material_contact.rod
test: build $(TEST_BIN) $(BUILD_DIR)/tests/test_participant $(BUILD_DIR)/tests/test_durable_fault
	"$(TEST_BIN)"
	$(PYTHON) tests/test_cli.py "$(BIN)"
	$(PYTHON) tests/test_build_root.py
	$(PYTHON) tests/test_two_body.py "$(BIN)"
	$(PYTHON) tests/test_rod.py "$(BIN)"
	$(PYTHON) tests/test_material.py "$(BIN)"
	"$(BUILD_DIR)/tests/test_participant"
	$(PYTHON) tests/test_durable.py "$(BIN)" "$(BUILD_DIR)/tests/test_durable_fault"
clean:
	$(PYTHON) scripts/build_root.py clean "$(BUILD_DIR)"

-include $(APP_OBJECTS:.o=.d) $(BUILD_DIR)/obj/src/main.d $(BUILD_DIR)/obj/tests/test_lifecycle.d $(BUILD_DIR)/obj/tests/test_participant.d $(BUILD_DIR)/obj/tests/test_durable_fault.d

.PHONY: build-inert test-inert run-inert
build-inert: prepare
	$(PYTHON) scripts/build_inert.py "$(BUILD_DIR)"
test-inert: build-inert
	"$(BUILD_DIR)/tests/physics_face"
	"$(BUILD_DIR)/tests/physics_face_support"
	$(PYTHON) tests/test_inert.py "$(BUILD_DIR)/bin/inert_proof"
run-inert: build-inert
	"$(BUILD_DIR)/bin/inert_proof" inert-robin-v1 8 200 5 hot

GUI_BUILD_DIR ?= $(BUILD_DIR)-gui
.PHONY: gui-build gui-test visual-artifact
gui-build: build-assembly
	$(PYTHON) scripts/build_gui.py "$(GUI_BUILD_DIR)" "$(BUILD_DIR)/generated"
gui-test: gui-build
	@mkdir -p "$(GUI_BUILD_DIR)/ui-proof"
	"$(GUI_BUILD_DIR)/thermal_sim_gui" --self-test "$(GUI_BUILD_DIR)/ui-proof"
visual-artifact: gui-test
	$(PYTHON) scripts/capture_png.py "$(GUI_BUILD_DIR)/ui-proof/first-frame.bmp" "$(GUI_BUILD_DIR)/ui-proof/first-frame.png"

$(BUILD_DIR)/tests/test_workbench: $(APP_OBJECTS) $(BUILD_DIR)/obj/src/workbench/session.o $(BUILD_DIR)/obj/tests/test_workbench.o | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-workbench
test-workbench: build $(BUILD_DIR)/tests/test_workbench
	@mkdir -p "$(GUI_BUILD_DIR)"
	$(PYTHON) scripts/test_session.py "$(BUILD_DIR)/tests/test_workbench" "$(GUI_BUILD_DIR)"
-include $(BUILD_DIR)/obj/src/workbench/session.d $(BUILD_DIR)/obj/tests/test_workbench.d
.PHONY: test-coupled
test-coupled: build-inert
	$(PYTHON) tests/test_coupled.py "$(BUILD_DIR)/bin/inert_workbench" "$(BUILD_DIR)/bin/inert_proof"

ASSEMBLY_NAMES := study heated scenario session persistence command transport control_profile cycle handoff json_exact
ASSEMBLY_OBJECTS := $(BUILD_DIR)/obj/src/inspection/report_attachment.o $(ASSEMBLY_NAMES:%=$(BUILD_DIR)/obj/src/assembly/%.o)
$(BUILD_DIR)/obj/cJSON.o: $(SHARED_ROOT)/shape/external/cjson/cJSON.c $(SHARED_ROOT)/shape/external/cjson/cJSON.h | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -c $< -o $@
$(BUILD_DIR)/bin/thermal_assembly_agent: $(APP_OBJECTS) $(ASSEMBLY_OBJECTS) $(BUILD_DIR)/obj/cJSON.o $(BUILD_DIR)/obj/src/workbench/session.o $(BUILD_DIR)/obj/src/assembly/cli.o | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: build-assembly test-assembly
build-assembly: build $(BUILD_DIR)/bin/thermal_assembly_agent
test-assembly: build-assembly
	$(PYTHON) tests/test_assembly.py "$(BUILD_DIR)/bin/thermal_assembly_agent"
-include $(ASSEMBLY_OBJECTS:.o=.d) $(BUILD_DIR)/obj/src/assembly/cli.d $(BUILD_DIR)/obj/cJSON.d

.PHONY: test-assembly-mcp
test-assembly-mcp: build-assembly
	$(PYTHON) tests/test_assembly_mcp.py "$(BUILD_DIR)/bin/thermal_assembly_agent"

.PHONY: test-cycles
test-cycles: build-assembly
	$(PYTHON) tests/test_cycles.py "$(BUILD_DIR)/bin/thermal_assembly_agent"

$(BUILD_DIR)/tests/test_json_exact: $(BUILD_DIR)/obj/src/assembly/json_exact.o $(BUILD_DIR)/obj/cJSON.o $(BUILD_DIR)/obj/tests/test_json_exact.o | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
.PHONY: test-json-exact
test-json-exact: $(BUILD_DIR)/tests/test_json_exact
	"$(BUILD_DIR)/tests/test_json_exact"
-include $(BUILD_DIR)/obj/tests/test_json_exact.d

# Numerical and external-heat boundaries qualify independently.
$(BUILD_DIR)/tests/thin_wall_driver: $(BUILD_DIR)/obj/tests/thin_wall_driver.o $(BUILD_DIR)/obj/core_thermal_material.o $(BUILD_DIR)/obj/core_thermal_material_rod.o | prepare
	@mkdir -p "$(@D)"
	$(CC) $(CFLAGS) $^ $(LDFLAGS) $(LDLIBS) -o $@
-include $(BUILD_DIR)/obj/tests/thin_wall_driver.d
.PHONY: test-thin-wall test-external-heat
test-thin-wall: $(BUILD_DIR)/tests/thin_wall_driver
	$(PYTHON) tests/test_thin_wall.py "$(BUILD_DIR)/tests/thin_wall_driver"
test-external-heat: build-assembly
	$(PYTHON) tests/test_external_heat.py "$(BUILD_DIR)/bin/thermal_assembly_agent"

.PHONY: test-heated-member
test-heated-member: build-assembly
	@test -n "$(STRUCTURAL_NATIVE)" || (echo "Select STRUCTURAL_NATIVE explicitly."; exit 2)
	$(PYTHON) tests/test_heated_member.py --native "$(BUILD_DIR)/bin/thermal_assembly_agent" --structural "$(STRUCTURAL_NATIVE)" --output "$(HEATED_REPORT)"

.PHONY: test-heated-study
test-heated-study: build-assembly
	@test -n "$(STRUCTURAL_NATIVE)" -a -n "$(STUDY_OUTPUT)" || (echo "Select STRUCTURAL_NATIVE and fresh STUDY_OUTPUT explicitly."; exit 2)
	$(PYTHON) tests/test_heated_study.py --native "$(BUILD_DIR)/bin/thermal_assembly_agent" --structural "$(STRUCTURAL_NATIVE)" --output "$(STUDY_OUTPUT)"

.PHONY: test-esp-import
test-esp-import: build-assembly
	@test -n "$(STRUCTURAL_NATIVE)" -a -n "$(STUDY_OUTPUT)" || (echo "Select STRUCTURAL_NATIVE and new STUDY_OUTPUT explicitly."; exit 2)
	$(PYTHON) tests/test_esp_import.py --native "$(BUILD_DIR)/bin/thermal_assembly_agent" --structural "$(STRUCTURAL_NATIVE)" --output "$(STUDY_OUTPUT)"

# Caller supplies an empty disposable fault build directory outside BUILD_DIR.
.PHONY: test-assembly-publication
test-assembly-publication: build-assembly
	@test -n "$(FAULT_DIR)" && mkdir "$(FAULT_DIR)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -c tests/assembly_publication_fault.c -o "$(FAULT_DIR)/fault.o"
	$(CC) $(CFLAGS) $(APP_OBJECTS) $(filter-out $(BUILD_DIR)/obj/src/assembly/persistence.o,$(ASSEMBLY_OBJECTS)) $(BUILD_DIR)/obj/cJSON.o $(BUILD_DIR)/obj/src/workbench/session.o $(BUILD_DIR)/obj/src/assembly/cli.o "$(FAULT_DIR)/fault.o" $(LDFLAGS) $(LDLIBS) -o "$(FAULT_DIR)/agent"
	$(PYTHON) tests/test_assembly_publication.py "$(FAULT_DIR)/agent"
