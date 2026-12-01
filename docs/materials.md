# Bounded material and thermal-contact laws: TS3

The additive `material-rod-v1` profile uses affine volumetric heat capacity Cv(T)
[J/(m3 K)] and conductivity k(T) [W/(m K)] between positive endpoint values on a
finite admitted temperature interval [Tmin,Tmax]. Volumetric capacity represents
rho*Cp for an implicitly constant density. This profile has no changing density,
latent heat or phase transformation. A physical material's appearance does not
select these numerical parameters.

Enthalpy density hv(T)=integral(Tmin..T) Cv(s) ds is a quadratic, strictly
increasing function. hv(Tmin)=0 is each fixed material's declared reference.
Cell stored energy E=volume*hv(T) is authoritative; temperature derives from it.
A bounded monotonic bisection inverts enthalpy with no out-of-range extrapolation.
References can differ across fixed materials without changing energy increments;
state cannot be reinterpreted under a different material/profile.

Each face has a constant nonnegative area-specific contact resistance Rc in
m2*K/W. Its conductance is A/(dx_left/(2*k_left)+Rc+dx_right/(2*k_right)). Boundary
faces have one half-cell resistance. Rc=0 means perfect contact; insulation is a
separate end kind. A large finite Rc approaches weak exchange, not exact insulation.
All face energy amounts are positive left-to-right and used with opposite cell
signs. Reservoir and prescribed source/sink budgets remain explicit.

A damped, bounded Picard iteration solves the backward-Euler enthalpy equation,
updating Cv, k and face conductance with temperature. Apparent capacity is the
exact secant for the affine Cv law. Each candidate must pass constitutive-energy,
returned-temperature/face consistency, domain and conservation gates. Accepted
energy is computed from prescribed power and the paired face amounts, then
inverted for copied temperature. Ninety-six iterations and forty damping trials
are the hard limits. Failure preserves accepted input/output bytes; the host does
not silently reduce the timestep or publish a partially accepted experiment.

Declared before testing: inversion/isolated analytical temperatures within 1e-8 K;
constant-property reduction and steady contact temperatures/flux within 1e-8;
closed-system and local/whole budgets within 8192*double_epsilon*absolute energy
scale per step, accumulated over repeated steps. Core nonlinear/face acceptance
uses 4096*double_epsilon*local scale and returned-temperature consistency 1e-8 K.
Independent energy-state RK4 reference and successive time refinement must show
first-order convergence (error ratios >=1.6 on halving) in the chosen bounded
nonlinear fixture. Tests retain fixed tolerances and report measured errors.

Bounds: 1..256 cells; prior area/width/power/duration bounds; 0<=Tmin<Tmax<=1e6 K
with span>=1e-6 K; positive Cv endpoints [1e-6,1e12] and k endpoints [1e-9,1e6];
Rc [0,1e12]. Properties/enthalpy outside the declared interval reject. Extreme
conditioning/property contrast may fail nonlinear acceptance; finite input bounds
do not guarantee convergence for every combination. No clipping or extrapolation.

The ephemeral --material-rod command does not persist state.
[TS4 durable experiments](durable.md) use this numerical profile separately.

Headless command: `thermal_sim --material-rod MODEL_FILE`. Strict decimal format:

```text
thermal-material-rod-v1 N AREA DT STEPS LEFT_KIND LEFT_K RIGHT_KIND RIGHT_K
dx Tmin Tmax Cv_at_min Cv_at_max k_at_min k_at_max initial_K power_W Rc_left
... exactly N cell rows ...
right_contact Rc_right
```

End kinds are `insulated` or `temperature`. Each cell's Rc_left belongs to its
left face; the final row supplies the right-end face resistance. Insulated ends
ignore their admitted contact value. Extra/missing/unsupported fields reject.
Output includes material reference temperatures, final Cv/k, nonlinear iteration
count, cell energies and paired face/source/sink/reservoir budgets. The example
`make run-material` evolves two cells with variable Cv and a finite contact.

## Local qualification — 2026-10-14

Strict core/host C11 builds and all test/smoke gates pass. The standalone core
suite checks 603 independent increasing/decreasing/constant enthalpy/inversion
pairs, contact limits, analytic isolated heating, nonlinear conservation and ten
rejected-step byte-preservation cases. The host suite has 78 material cases,
including mixed material references, finite weak contact, the 256-cell equilibrium,
constant-property reduction, strict input and partial-run refusal.

Maximum isolated analytic inversion/heating temperature error is
1.1368683772161603e-13 K; maximum test energy-budget residual is
5.684341886080802e-14 J. Steady contact temperature errors are at most
5.684341886080802e-14 K. These are fixture results, not whole-profile exhaustive
accuracy bounds. Existing TS1/TS2 numerical source/tests still pass unchanged.

An independent RK4 energy-state reference for two insulated cells with affine
Cv and k converges to 342.57070403075517 / 368.8984329525895 K at t=1 s.
Halving the reference timestep changes temperatures by 5.684341886080802e-14 K.
The implemented backward-Euler time errors are larger and converge first-order:

| Step (s) | Maximum temperature error to RK4 (K) | Reduction on halving |
| --- | ---: | ---: |
| 0.1 | 1.1515727 | — |
| 0.05 | 0.58725947 | 1.961 |
| 0.025 | 0.29660245 | 1.980 |
| 0.0125 | 0.14905808 | 1.990 |

Accurate enthalpy inversion and conservative accounting do not remove timestep
error. Choose/refine the timestep for the required temperature accuracy.

The editable contact fixture has area 1 m2, two 0.5 m cells, Cv increasing from
2 to 4 J/(m3 K) across 250..450 K, k=1 W/(m K), Rc=1 m2*K/W at the interface,
and 400/300 K reservoirs. Bulk resistance 1 K/W plus contact 1 K/W gives 50 W
steady flow. Cell centers approach 387.5 / 312.5 K, with contact-face limits
375 / 325 K and a 50 K jump. Starting from 350 K, stored energy rises from
250 J to 257.03125000001381 J relative to 250 K. Reservoir energy accounts for
that increase; final whole-run residual is 1.8189894035458565e-12 J. Maximum
observed nonlinear iterations per step is 43, within the 96-iteration bound.
These are synthetic laws/inputs, not measured materials or calibrated contacts.
