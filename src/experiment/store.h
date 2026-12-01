#ifndef THERMAL_SIM_STORE_H
#define THERMAL_SIM_STORE_H
#include "thermal_sim/participant.h"
#include <stddef.h>
#include <stdio.h>
#define THERMAL_SIM_STORE_MAX_BYTES 131072u
uint64_t thermal_sim_hash_bytes(const void *bytes,size_t count);
int thermal_sim_checkpoint_encode(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,
    uint64_t model_hash,char *out,size_t capacity,size_t *length);
int thermal_sim_checkpoint_decode(const char *bytes,size_t length,ThermalSimParticipantPlan *p,
    ThermalSimParticipantState *s,uint64_t expected_model_hash);
int thermal_sim_store_read(int dirfd,const char *name,char **out,size_t *length);
/* Return 0 success; 1 failure before publication; 2 publication uncertain.
 * Never automatically retry an uncertain effect. inspect/resume the same run.
 * fault=1 exits before publication, 2 exits after publication (test driver only). */
int thermal_sim_store_publish(int dirfd,const char *bytes,size_t length,uint64_t expected_hash,int fresh,int fault);
#endif
