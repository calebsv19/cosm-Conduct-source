# One-dimensional conduction: TS2 contract

The `rod-constant-v1` profile is cell-centered finite volume on an orthogonal 1D
rod of constant cross-section. Each cell has a positive width, conductivity k
(W/(m K)) and volumetric heat capacity cv (J/(m3 K)). Its capacity is cv*A*dx
(J/K) and stored energy is capacity*T (J), relative to 0 K. All material
properties are constant. Adjacent cells have perfect contact. Geometry and
properties remain fixed for accepted state. Layers are represented by cells;
layer interfaces must align with cell faces.

A face conductance is A/(dx_left/(2*k_left)+dx_right/(2*k_right)). This is the
series sum of half-cell resistances. A prescribed-temperature end uses its
boundary half-cell resistance dx/(2*k*A); an insulated end has zero conductance.
Positive face transfer points left to right. The same internal face amount enters
one cell and leaves the other. Left/right reservoir transfers into the rod are
reported separately. Sources and sinks are signed cell powers; no implicit loss.

Backward Euler solves a tridiagonal diffusion system in O(N), using the new
cell temperatures for face fluxes. Face amounts are dt times the new-state
flux, the backward-Euler quadrature approximation to integrated transfer.
The linear solve uses increments relative to accepted temperature so a uniform
equilibrium has exactly zero right-hand side. It is first-order in time; the uniform
homogeneous discretization is second-order in space. Stability alone does not
establish temporal accuracy; large steps over-damp transient modes. Cell energy
and budgets are copied candidate outputs. Invalid input, temperature excursions,
failed pivots or conservation checks preserve output bytes and accepted state.
The existing two-body exact method remains unchanged.

Declared before qualification: validate steady linear/layered resistance with
absolute temperature/flux error <=1e-8 in the unit-scale fixtures. Validate
homogeneous sine transient against its independent discrete eigenmode to
1e-8 K and against the continuous analytical solution with refinement. Spatial
refinement must reduce error by >=3 on each doubling in the selected asymptotic
range; temporal refinement must reduce error by >=1.7 per halving, compared to
the semidiscrete exponential so spatial error does not mask time convergence.
Insulated total-energy and all cell/whole-system budget errors use
4096*double_epsilon*sum(abs(initial/final/source/boundary/face energies), floor 1 J)
per step, accumulating the roundoff allowance over repeated steps. Core admission
uses 2048*double_epsilon times the analogous scale. Tolerances allow double
roundoff; they are not experimentally identified physical acceptance limits.

Numerical admission: 1..256 cells; area [1e-12,1e6] m2; width [1e-9,1e6] m;
k [1e-9,1e6] W/(m K); cv [1e-6,1e12] J/(m3 K); T [0,1e6] K;
|power|<=1e12 W per cell; dt [1e-9,1e9] s. All values finite. Extreme combinations
can exceed usable matrix conditioning and reject; the ranges are not a guarantee
that every combination is numerically resolvable. No clipping or silent repair.

TS2 is locally verified; detailed results follow below.
No variable properties, thermal contact law, radiation, phase change, 3D mesh,
checkpoint protocol or cross-program coupling is part of TS2.

Headless command: `thermal_sim --rod MODEL_FILE`. The strict text format is:

```text
thermal-rod-v1 N AREA DT STEPS LEFT_KIND LEFT_K RIGHT_KIND RIGHT_K
dx_m k_w_per_m_k cv_j_per_m3_k initial_k power_w
... exactly N cell rows ...
```

Each end kind is `temperature` or `insulated`; insulated ends still require a
finite in-range placeholder temperature, conventionally zero. Decimal/scientific
numbers only. Extra tokens/data, missing rows, unsupported end/profile names and
invalid ranges reject. The host limits steps to 100000. It publishes the final
profile and cumulative face/source/sink/reservoir budgets only after every step
succeeds. `make run-rod` uses the editable layered-wall fixture.

## Local qualification — 2026-10-14

Standalone core and host strict C11 builds, core atomicity/accounting tests,
30 rod cases and the existing two-body/lifecycle/CLI/cleanup suites pass.
Maximum discrete-mode oracle error: 1.5916157281026244e-12 K.
Maximum whole-system residual among rod test cases: 8.992806499463768e-13 J.
Layered steady-state temperature and 40 W flux checks pass for 4, 8 and 16 cells.
Insulated tests cover both heterogeneous bodies and a cosine diffusion mode.
One-cell and 256-cell cases qualify the supported count boundaries.

| Spatial cells | Continuous sine-solution error (K) | Reduction on doubling |
| --- | ---: | ---: |
| 8 | 0.046155786 | — |
| 16 | 0.011781749 | 3.918 |
| 32 | 0.0029862136 | 3.945 |
| 64 | 0.00077462993 | 3.855 |

Spatial runs use t=0.1 s, dt=2e-6 s. Temporal runs hold 64 cells fixed
and compare to the semidiscrete exponential:

| Time step (s) | Temporal error (K) | Reduction on halving |
| --- | ---: | ---: |
| 0.01 | 0.17425186 | — |
| 0.005 | 0.088873852 | 1.961 |
| 0.0025 | 0.04488984 | 1.980 |
| 0.00125 | 0.022560236 | 1.990 |

The 256-cell equilibrium test initially exposed absolute-temperature cancellation
that failed the conservation gate. The increment solve repaired it with no
change to tolerances; the case remains in tests/test_rod.py.

The editable layered-wall fixture has two 0.5 m layers at k=1 and k=0.25 W/(m K),
area 1 m2, cv=100 J/(m3 K) and reservoirs 400/300 K. Its exact steady resistance
is 2.5 K/W, giving 40 W flow and a 380 K interface. After 100 steps of 10 s,
stored energy reaches 36500 J from 35000 J. Reservoirs contribute +41865.625 J
and approximately -40365.625 J; budget residual is -2.1827872842550278e-11 J.
These are synthetic numerical inputs, not a characterized physical wall.
