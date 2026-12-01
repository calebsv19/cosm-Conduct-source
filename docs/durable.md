# Durable experiments and thermal participant adapter: TS4

The qualified durable profile is material-rod-v1, using the existing TS3 native
energy state and immutable model. Earlier ephemeral commands remain available;
other profiles are refused by durable admission. No fluid solver is invoked.

Exact model time reuses core_sim rational periods, checked integer ticks and
fixed-step schedules. The user supplies a positive rational step and a nonzero
run-domain identity; a derived timebase and exact horizon must fit uint64 and the
1e9 ticks/s bound. Numerical dt is one fixed double conversion of that rational.
The model file's numerical dt must match it; no rational is guessed from a float.
Model-clock advancement uses integer arithmetic, independent of observations.

A frozen copy of the input model and an engine source/toolchain fingerprint bind
the run. Checkpoints encode accepted cell energies, exact clock/index, cumulative
source/sink/face/incoming-cell budgets and a last-input replay fingerprint.
Canonical hexadecimal doubles preserve bits. FNV64 wire/model fingerprints detect
accidental corruption; they are not authentication. There are no hidden TS3
history variables or replay-based reconstruction of native state.

The host stages one numerical candidate, then atomically publishes/fsyncs its
checkpoint, and only then adopts it in memory. Cooperating writers use a local
exclusive file lock. Readers use a shared lock and copied values. Publication
uncertainty stops execution; inspect/resume the same run instead of blind retry.
Controlled before/after-publication process exits qualify recovery; power-loss
and arbitrary non-cooperating filesystem writers are not qualified.

The host participant API admits one uniform-rate integrated-energy record over
one exact step, explicit cell-index support, quantity/unit/profile IDs 1 and
zero unknown required features. Shared core_sim metadata checks complement native
payload/domain/budget checks. Incoming joules are separate from prescribed power
and boundary energy. Identical latest-step retry returns REPLAY without outputs
or numerical advancement; changed/stale/future/off-grid input refuses. Observers
copy temperatures without advancing or exposing writable state.

Predeclared proof: uninterrupted/split/recovered native energies and budgets must
match bit-for-bit under the same engine/model and cadence. Exact timestamps must
match integer index*step_ticks. Corrupt/foreign/unsupported inputs must refuse
before accepted checkpoint changes. Adapter invalid/replay/conflict paths preserve
accepted input/output bytes; native energy budgets use existing roundoff scales.
This TS4 contract is unchanged by the separate TS5 inert proof;
physical calibration and joint durable coupling remain outside this profile.

## Commands and retained state

After building the host, choose a new run directory below a fresh parent:

```sh
THERMAL_RUN_PARENT=$(mktemp -d /private/tmp/thermal-experiment.XXXXXX)
THERMAL_RUN="$THERMAL_RUN_PARENT/run"
"$THERMAL_BUILD/bin/thermal_sim" --experiment-create tests/fixtures/material_contact.rod "$THERMAL_RUN" 501 1 1
"$THERMAL_BUILD/bin/thermal_sim" --experiment-run "$THERMAL_RUN" 37
"$THERMAL_BUILD/bin/thermal_sim" --experiment-inspect "$THERMAL_RUN"
"$THERMAL_BUILD/bin/thermal_sim" --experiment-run "$THERMAL_RUN" 100
```

Create arguments are MODEL RUN DOMAIN STEP_NUM STEP_DEN. The supplied ratio must
match the model's dt; total_steps comes from the frozen model. Run takes an
absolute accepted step count, not additional steps. It refuses rewind or a stop
beyond the horizon. Repeating the current stop is an unchanged success.
Inspect uses a shared lock and does not advance or rewrite the checkpoint.
Keep a run outside generated build roots. Existing destinations are refused.

A run contains model.rod, immutable plan.txt, accepted checkpoint.txt and .lock.
Unpublished staging files are not recovery authority. Resume reads the accepted
checkpoint directly, validates its identity, native domain and energy budgets,
and reconstructs the exact clock from the accepted index. Foreign engine or
model bytes refuse; there is no migration tool. Build source/toolchain/flag changes
can change the engine identity. The state format is deliberately profile-specific.

## Native adapter and qualified evidence

[participant.h](../include/thermal_sim/participant.h) defines the public C API.
The caller owns immutable model/cadence and producer provenance/availability,
passes one integrated-joule value per cell, stages into disjoint output storage,
and explicitly adopts a successful candidate. Quantity, unit, support, adapter
and profile IDs are all 1 for cell-energy-j-v1; unknown required features refuse.
A declared opaque producer provides schedule metadata only. The separate TS5 qualification uses local native gas linkage;
this durable CLI has no fluid transport or joint restart protocol. The durable CLI currently stages
with no incoming exchange; C tests separately qualify exchange/checkpoint/replay.

The verified suite covers 56 durable CLI checks and 17 adapter unchanged-output
paths. Uninterrupted, split at step 7/20 and process-exit recovery runs produce
bit-identical native energy/budget hex strings with the same engine and cadence
(run-domain identities intentionally differ). Before-publication exit restores
step 0; after-publication exit restores step 1. Three 1/3-second steps terminate
at exactly 1/1 seconds. The contact example resumes at step 37 and reaches step
100 at 100/1 seconds. Numerical dt remains a double; exact timestamps do not
eliminate discretization error or provide real-time scheduling guarantees.

Refusal tests cover unsupported profiles/features/units, off-grid/stale/future
exchange, foreign domain/engine, changed frozen models, bad native budgets,
truncation/trailing bytes, symlinked checkpoints, concurrent ownership and
numerical failure. Refusal preserves accepted state. Controlled process exits
are a bounded local POSIX recovery proof, not physical power-loss qualification.
