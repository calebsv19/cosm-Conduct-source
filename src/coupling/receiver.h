#ifndef THERMAL_INERT_RECEIVER_H
#define THERMAL_INERT_RECEIVER_H
#include "thermal_sim/participant.h"
#define THERMAL_RECEIVER_MAX_CELLS 2
/* v1: lower Z face -> cell 0 of an insulated 1D constant-law solid.
 * Source SHA256s are caller-verified identity assertions, not authentication.
 * Physical gas support, h and the temporary face law belong to the producer.
 * Fixed config, disjoint accepted/output/receipt storage; no IO or adoption. */
typedef struct {
 unsigned version,cells,quantity,unit,sign; /* all 1 except cells 1..2; Q is signed J into solid */
 char fixture_sha256[65],producer_sha256[65],support_sha256[65];
 double face_lo_m[3],face_hi_m[3],area_m2,reference_k,max_k;
 double width_m[2],cv_j_m3_k[2],conductivity_w_m_k[2],initial_k[2];
 CoreSimTimebase timebase;uint64_t total_steps,window_steps;
} ThermalReceiverConfig;
typedef struct {
 ThermalReceiverConfig config;uint64_t binding;
 ThermalSimParticipantPlan plan;ThermalSimParticipantState solid;
 double received_q_j;uint64_t windows;
} ThermalReceiver;
typedef struct {
 char fixture_sha256[65],producer_sha256[65],support_sha256[65];
 uint64_t binding,sequence,source_checkpoint_ref,payload_hash;
 unsigned quantity,unit,sign;
 CoreSimTimeInterval interval;double q_j;
} ThermalReceiverExchange;
typedef struct {
 CoreSimTimePoint time;unsigned cells;double temperature_k[2],temperature_rise_k[2];
 double enthalpy_j[2],capacity_j_k[2],received_q_j,solid_change_j,balance_residual_j;
} ThermalReceiverObservation;
typedef struct {
 CoreSimTimeInterval interval;uint64_t source_checkpoint_ref,payload_hash;
 double q_j,allocated_q_j,time_residual_j;
 ThermalReceiverObservation accepted_candidate;
} ThermalReceiverReceipt;
int thermal_receiver_init(const ThermalReceiverConfig *config,ThermalReceiver *out);
int thermal_receiver_observe(const ThermalReceiver *accepted,ThermalReceiverObservation *out);
/* Explicit packet builder; the caller attests its producer source/checkpoint and
 * integrated Q. The FNV payload hash detects mutation, not producer authenticity. */
int thermal_receiver_exchange_make(const ThermalReceiver *accepted,CoreSimTimeInterval interval,
 uint64_t source_checkpoint_ref,double q_j,ThermalReceiverExchange *out);
/* Returns a staged candidate only. Joint gas/solid publication remains host-owned.
 * Exact one-window coverage and availability at its end; no replay advance. */
int thermal_receiver_stage(const ThermalReceiver *accepted,const ThermalReceiverExchange *input,
 CoreSimTimePoint available_through,ThermalReceiver *out,ThermalReceiverReceipt *receipt);
#endif
