# Two-body constant-property experiment

TS1 profile `two-body-constant-v1` assumes two internally uniform temperatures,
constant positive total heat capacities C0,C1 in J/K, a nonnegative conductance G
in W/K and constant prescribed signed powers P0,P1 in W over each step.
E_i=C_i*T_i uses joules relative to 0 K; temperature is absolute kelvin.
Positive power enters a body. A single signed transfer enters body 0 and leaves
body 1. There is no implicit ambient loss, reservoir, radiation or spatial field.
This is a mathematical lumped model, not calibrated material or engineering proof.

The UI-free core owns state admission and evolution. The host owns CLI and study
policy. `core_thermal_init` creates energy state; `core_thermal_step` takes accepted
state and returns a candidate with copied temperatures, external energy, signed
pair exchange, stored change and a residual. It never mutates accepted input;
every failure preserves output bytes. The caller commits only a successful result.
Output/input aliasing is unsupported. Calls need no allocation or global state.

The equations are C0*dT0/dt=P0+G*(T1-T0) and
C1*dT1/dt=P1-G*(T1-T0). Their constant-coefficient solution is integrated exactly
up to floating-point rounding. For G>0, the temperature difference relaxes with
rate lambda=G*(1/C0+1/C1). With no external power, equilibrium is
(C0*T0+C1*T1)/(C0+C1). With G=0, each energy changes only by P_i*dt.
`expm1` and a small-argument series avoid weak-exchange cancellation.
The state update evaluates the algebraic source-plus-exchange combination in
mean/decaying modes to avoid subtracting huge opposing powered terms; the budget
still reports one equal/opposite pair transfer. The model must remain fixed for
an accepted state. Rounding can make the reported budgets differ by the stated
residual tolerance; joules are floating-point, not exact integer quanta.
There is no explicit-method stability step restriction or spatial discretization.

Admission bounds are a declared numerical profile, not physical property data:
C in [1e-6,1e12] J/K; G in [0,1e12] W/K; T in [0,1e6] K;
|P|<=1e12 W; dt in [1e-9,1e9] seconds. All values must be finite.
Endpoint and interior extrema of the continuous solution must stay in range.
Overflow, invalid data, range excursions and failed energy checks reject the step.
The host limits runs to 1..100000 steps. Decimal/scientific inputs only; hex,
NaN/infinity, missing/trailing arguments and duplicate commands reject.

Qualification tolerances declared before tests: independent 70-digit Decimal
mean/difference oracle temperatures use 2e-10 K + 1e-13*max(1,|T|)*steps.
Energy checks use 256*double_epsilon*budget_scale*steps, where budget_scale sums
absolute initial/final energies, external energies and pair exchange with a 1 J
floor. The core's per-step admission uses 128*double_epsilon times its analogous
scale. These allow roundoff and accumulated rounding, not model error. Exact
opposite-sign pair accounting and failed-output byte identity are tested without
a numerical tolerance. Small signals below the storage precision are not resolved.

The command is:

```sh
<build>/bin/thermal_sim --two-body C0 C1 G T0 T1 P0 P1 DT STEPS
```

`make BUILD_DIR=<fresh-root> run-two-body` runs the default unforced case:
100/200 J/K, 10 W/K, 400/300 K, 100 one-second steps. Output separates positive
source, positive sink, signed per-body external energy, opposite internal exchange,
stored-energy change and balance residual. Boundary exchange is explicitly zero.
The host prints results only after every requested step succeeds. A failed run
reports the failed step and accepted-step count on stderr and publishes no result.
The earlier scaffold-only `--headless-smoke` remains available and advances no model.
Elapsed time is a derived floating-point report, not the exact-time/checkpoint
protocol used by [TS4 material experiments](durable.md). This two-body command
remains ephemeral and does not invoke the separate rod solver or coupling.
