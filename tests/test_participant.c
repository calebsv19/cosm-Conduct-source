#include "thermal_sim/participant.h"
#include "experiment/store.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL participant line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static unsigned refusals;
static ThermalSimParticipantPlan plan(void) {
    ThermalSimParticipantPlan p={0};p.version=1;p.profile=1;p.timebase=(CoreSimTimebase){42,10};
    p.step_seconds=(CoreSimTimeRatio){1,10};p.step_ticks=1;p.total_steps=4;
    p.model.count=1;p.model.area_m2=1;p.model.width_m[0]=1;
    p.model.material[0]=(CoreThermalMaterial){250,450,2,4,1,1};p.initial_k[0]=350;p.power_w[0]=1;
    return p;
}
static void refusal(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,CoreSimTimeInterval interval,
    const ThermalSimParticipantExchange *input,CoreSimTimePoint frontier,ThermalSimParticipantStatus expected) {
    ThermalSimParticipantState out,before,saved=*s;memset(&out,0x5a,sizeof(out));memcpy(&before,&out,sizeof(out));
    CHECK(thermal_sim_participant_stage(p,s,interval,input,frontier,&out)==expected);
    CHECK(memcmp(&out,&before,sizeof(out))==0&&memcmp(&saved,s,sizeof(saved))==0);++refusals;
}
int main(void) {
    ThermalSimParticipantPlan p=plan();ThermalSimParticipantState initial,accepted;
    CHECK(thermal_sim_participant_init(&p,&initial)==0);
    CoreSimTimeInterval interval;CHECK(thermal_sim_participant_interval(&p,0,&interval)==0);
    double energy[1]={2};ThermalSimParticipantExchange input;
    CHECK(thermal_sim_participant_exchange_make(&p,interval,99,energy,&input)==0);
    CHECK(thermal_sim_participant_stage(&p,&initial,interval,&input,interval.end,&accepted)==0);
    CHECK(accepted.time.ticks==1&&accepted.completed_steps==1&&accepted.cell_exchange_j[0]==2);
    CHECK(fabs(accepted.native.energy_j[0]-initial.native.energy_j[0]-2.1)<1e-12);
    CHECK(fabs(accepted.source_j-.1)<1e-15&&accepted.faces_j[0]==0&&accepted.faces_j[1]==0);
    ThermalSimParticipantState observed=accepted;double temperature[256];
    CHECK(thermal_sim_participant_observe(&p,&accepted,temperature)==0&&temperature[0]>350);
    CHECK(memcmp(&observed,&accepted,sizeof(accepted))==0);
    refusal(&p,&accepted,interval,&input,interval.end,THERMAL_SIM_PARTICIPANT_REPLAY);
    ThermalSimParticipantExchange changed=input;changed.channel.required_features=1;
    refusal(&p,&initial,interval,&changed,interval.end,THERMAL_SIM_PARTICIPANT_UNSUPPORTED);
    changed=input;changed.channel.unit_id=2;
    refusal(&p,&initial,interval,&changed,interval.end,THERMAL_SIM_PARTICIPANT_UNSUPPORTED);
    changed=input;changed.channel.profile_id=2;
    refusal(&p,&initial,interval,&changed,interval.end,THERMAL_SIM_PARTICIPANT_UNSUPPORTED);
    changed=input;changed.record.semantic_version=2;
    refusal(&p,&initial,interval,&changed,interval.end,THERMAL_SIM_PARTICIPANT_UNSUPPORTED);
    changed=input;changed.cells=2;
    refusal(&p,&initial,interval,&changed,interval.end,THERMAL_SIM_PARTICIPANT_INVALID);
    changed=input;changed.energy_j[0]=3;
    refusal(&p,&initial,interval,&changed,interval.end,THERMAL_SIM_PARTICIPANT_INVALID);
    refusal(&p,&initial,interval,&input,interval.begin,THERMAL_SIM_PARTICIPANT_INVALID);
    energy[0]=3;CHECK(thermal_sim_participant_exchange_make(&p,interval,99,energy,&changed)==0);
    refusal(&p,&accepted,interval,&changed,interval.end,THERMAL_SIM_PARTICIPANT_CONFLICT);
    CoreSimTimeInterval wrong=interval;wrong.end.ticks++;
    refusal(&p,&initial,wrong,NULL,wrong.end,THERMAL_SIM_PARTICIPANT_INVALID);
    ThermalSimParticipantPlan bad=p;bad.profile=2;
    refusal(&bad,&initial,interval,NULL,interval.end,THERMAL_SIM_PARTICIPANT_UNSUPPORTED);
    bad=p;bad.required_features=1;
    refusal(&bad,&initial,interval,NULL,interval.end,THERMAL_SIM_PARTICIPANT_UNSUPPORTED);
    bad=p;bad.timebase.domain=43;
    refusal(&bad,&initial,interval,NULL,interval.end,THERMAL_SIM_PARTICIPANT_INVALID);
    bad=p;bad.timebase.ticks_per_second=2000000000;
    refusal(&bad,&initial,interval,NULL,interval.end,THERMAL_SIM_PARTICIPANT_INVALID);
    char encoded[THERMAL_SIM_STORE_MAX_BYTES];size_t length;
    CHECK(thermal_sim_checkpoint_encode(&p,&accepted,7,encoded,sizeof(encoded),&length)==0);
    ThermalSimParticipantState restored;
    CHECK(thermal_sim_checkpoint_decode(encoded,length,&p,&restored,7)==0);
    CHECK(restored.native.energy_j[0]==accepted.native.energy_j[0]&&restored.cell_exchange_j[0]==2&&restored.time.ticks==1);
    refusal(&p,&restored,interval,&input,interval.end,THERMAL_SIM_PARTICIPANT_REPLAY);
    CoreSimTimeInterval next;CHECK(thermal_sim_participant_interval(&p,1,&next)==0);
    ThermalSimParticipantState second;
    CHECK(thermal_sim_participant_stage(&p,&restored,next,NULL,next.end,&second)==0);
    refusal(&p,&second,interval,&input,interval.end,THERMAL_SIM_PARTICIPANT_CONFLICT);
    energy[0]=-1e12;CHECK(thermal_sim_participant_exchange_make(&p,next,100,energy,&changed)==0);
    refusal(&p,&restored,next,&changed,next.end,THERMAL_SIM_PARTICIPANT_SOLVE_FAILED);
    printf("PASS participant native joules/exact time, copied observer, checkpoint/replay ledger and %u unchanged-output paths\n",refusals);
    return 0;
}
