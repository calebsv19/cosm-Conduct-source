#include "store.h"
#include "thermal_sim_engine.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

uint64_t thermal_sim_hash_bytes(const void *bytes,size_t n) {
    const unsigned char *p=bytes;uint64_t hash=UINT64_C(14695981039346656037);
    for(size_t i=0;i<n;++i){hash^=p[i];hash*=UINT64_C(1099511628211);}return hash;
}
static int append(char *out,size_t capacity,size_t *used,const char *format,...) {
    va_list args;va_start(args,format);int n=vsnprintf(out+*used,capacity-*used,format,args);va_end(args);
    if(n<0||(size_t)n>=capacity-*used)return 1;
    *used+=(size_t)n;return 0;
}
int thermal_sim_checkpoint_encode(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,uint64_t model,
    char *out,size_t capacity,size_t *length) {
    if(!out||!length||thermal_sim_participant_validate(p,s))return 1;
    size_t used=0;
    if(append(out,capacity,&used,"thermal-checkpoint-v1 material-rod-v1 cell-energy-j-v1\nengine %s\nmodel %016" PRIx64 "\n",THERMAL_SIM_ENGINE_ID,model)||
       append(out,capacity,&used,"clock %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
              p->timebase.domain,p->timebase.ticks_per_second,p->step_ticks,p->total_steps,s->completed_steps)||
       append(out,capacity,&used,"budget %a %a\nledger %016" PRIx64 "\ncells %u\n",s->source_j,s->sink_j,s->last_input_hash,p->model.count))return 1;
    for(unsigned i=0;i<p->model.count;++i)
        if(append(out,capacity,&used,"cell %u %a %a\n",i,s->native.energy_j[i],s->cell_exchange_j[i]))return 1;
    for(unsigned i=0;i<=p->model.count;++i)if(append(out,capacity,&used,"face %u %a\n",i,s->faces_j[i]))return 1;
    uint64_t checksum=thermal_sim_hash_bytes(out,used);
    if(append(out,capacity,&used,"checksum %016" PRIx64 "\n",checksum))return 1;
    *length=used;return 0;
}
int thermal_sim_checkpoint_decode(const char *bytes,size_t length,ThermalSimParticipantPlan *p,ThermalSimParticipantState *out,uint64_t model) {
    if(!bytes||!p||!out||length<26||length>THERMAL_SIM_STORE_MAX_BYTES||memcmp(bytes+length-26,"checksum ",9))return 1;
    uint64_t checksum;char tail;
    if(sscanf(bytes+length-17,"%16" SCNx64 "%c",&checksum,&tail)!=2||tail!='\n'||
       checksum!=thermal_sim_hash_bytes(bytes,length-26))return 1;
    FILE *file=tmpfile();if(!file)return 1;
    if(fwrite(bytes,1,length-26,file)!=length-26||fseek(file,0,SEEK_SET)){fclose(file);return 1;}
    ThermalSimParticipantState state={0};char profile[64],exchange[64],engine[65];uint64_t observed_model,domain,rate,step,total;
    unsigned count;
    int valid=fscanf(file,"thermal-checkpoint-v1 %63s %63s\nengine %64s\nmodel %" SCNx64 "\nclock %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64 "\nbudget %la %la\nledger %" SCNx64 "\ncells %u\n",
        profile,exchange,engine,&observed_model,&domain,&rate,&step,&total,&state.completed_steps,&state.source_j,&state.sink_j,&state.last_input_hash,&count)==13;
    if(!valid||strcmp(profile,"material-rod-v1")||strcmp(exchange,"cell-energy-j-v1")||strcmp(engine,THERMAL_SIM_ENGINE_ID)||observed_model!=model||
       domain!=p->timebase.domain||rate!=p->timebase.ticks_per_second||step!=p->step_ticks||total!=p->total_steps||count!=p->model.count){fclose(file);return 1;}
    state.native.count=count;
    for(unsigned i=0;i<count;++i){unsigned index;if(fscanf(file,"cell %u %la %la\n",&index,&state.native.energy_j[i],&state.cell_exchange_j[i])!=3||index!=i){fclose(file);return 1;}}
    for(unsigned i=0;i<=count;++i){unsigned index;if(fscanf(file,"face %u %la\n",&index,&state.faces_j[i])!=2||index!=i){fclose(file);return 1;}}
    int io_error=ferror(file);if(fclose(file)||io_error)return 1;
    CoreSimDuration elapsed;
    if(core_sim_duration_make(p->timebase,p->step_ticks,&elapsed)||core_sim_duration_scale(elapsed,(CoreSimTimeRatio){state.completed_steps,1},&elapsed)||
       core_sim_time_point_make(p->timebase,elapsed.ticks,&state.time))return 1;
    /* Time is reconstructed from the exact accepted index before full validation. */
    if(thermal_sim_participant_validate(p,&state))return 1;
    char *canonical=malloc(THERMAL_SIM_STORE_MAX_BYTES);if(!canonical)return 1;size_t canonical_length;
    int bad=thermal_sim_checkpoint_encode(p,&state,model,canonical,THERMAL_SIM_STORE_MAX_BYTES,&canonical_length)||canonical_length!=length||memcmp(bytes,canonical,length);
    free(canonical);if(bad)return 1;*out=state;return 0;
}
