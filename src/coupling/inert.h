#ifndef THERMAL_SIM_INERT_H
#define THERMAL_SIM_INERT_H
#include "thermal_sim/participant.h"
#include "physics_sim_heated_face.h"
/* Qualification profile: one fixed gas slab -> rod cell 0, constant capacity.
 * Caller owns native gas allocations; disjoint accepted/candidate storage.
 * Stage leaves accepted gas/solid and result untouched on all failures. */
typedef struct {
    double q_j, mapping_residual_j, time_residual_j, joint_residual_j;
    uint64_t end_tick;
} ThermalInertReceipt;
int thermal_inert_stage(const ThermalSimParticipantPlan *plan,
    const ThermalSimParticipantState *solid, const CfdOpenAtmosphere3d *gas,
    CfdOpenAtmosphere3d *work, PhysicsSimHeatedFace face, double depth,
    uint64_t substeps, double accepted_q_j, ThermalSimParticipantState *out,
    ThermalInertReceipt *receipt);
/* Uniform-rate integrated payload reconstruction, using shared overlap weights.
 * Source support must be tiled once by aligned participant intervals. */
int thermal_inert_rebin(const ThermalSimParticipantPlan *plan,
    uint64_t first_step, uint64_t substeps, double q_j, double *out);
void thermal_inert_copy_gas(CfdOpenAtmosphere3d *out,const CfdOpenAtmosphere3d *in);
#endif
