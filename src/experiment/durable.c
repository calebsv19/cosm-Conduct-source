#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#include "durable.h"
#include "store.h"
#include "app/material_experiment.h"
#include "thermal_sim_engine.h"
#include <fcntl.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static int locked_directory(const char *path,int fresh,int writer,int *lock) {
    int dir=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);if(dir<0)return -1;
    int fd=openat(dir,".lock",(writer?O_RDWR:O_RDONLY)|O_NOFOLLOW|(fresh?O_CREAT|O_EXCL:0),0600);
    struct stat st;
    if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||flock(fd,(writer?LOCK_EX:LOCK_SH)|LOCK_NB)) {
        if(fd>=0)close(fd);
        close(dir);return -1;
    }
    *lock=fd;return dir;
}
static int write_once(int dir,const char *name,const char *data,size_t n) {
    int fd=openat(dir,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);if(fd<0)return 1;
    size_t used=0;int bad=0;
    while(used<n){ssize_t got=write(fd,data+used,n-used);if(got<=0){bad=1;break;}used+=(size_t)got;}
    if(fsync(fd))bad=1;
    if(close(fd))bad=1;
    return bad;
}
static int parse_model(const char *bytes,size_t n,ThermalSimMaterialExperiment *out) {
    FILE *file=tmpfile();if(!file)return 1;
    int status=fwrite(bytes,1,n,file)!=n||fseek(file,0,SEEK_SET)||thermal_sim_material_load_stream(file,out);
    if(fclose(file))status=1;
    return status;
}
static int make_plan(const ThermalSimMaterialExperiment *e,uint64_t domain,uint64_t num,uint64_t den,ThermalSimParticipantPlan *out) {
    ThermalSimParticipantPlan p={0};p.version=1;p.profile=1;p.model=e->model;p.total_steps=e->steps;
    memcpy(p.initial_k,e->initial_k,sizeof(p.initial_k));memcpy(p.power_w,e->power_w,sizeof(p.power_w));
    CoreSimDuration duration;
    if(core_sim_time_ratio_make(num,den,&p.step_seconds)||!p.step_seconds.numerator||
       core_sim_timebase_from_periods(domain,&p.step_seconds,1,1000000000,&p.timebase)||
       core_sim_duration_from_seconds(p.timebase,p.step_seconds,&duration))return 1;
    p.step_ticks=duration.ticks;
    if(e->dt_s!=(double)p.step_seconds.numerator/(double)p.step_seconds.denominator)return 1;
    ThermalSimParticipantState state;if(thermal_sim_participant_init(&p,&state))return 1;
    *out=p;return 0;
}
static int manifest_encode(const ThermalSimParticipantPlan *p,uint64_t model,char *out,size_t *length) {
    int n=snprintf(out,1024,"thermal-experiment-v1 material-rod-v1 %s %016" PRIx64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRIu64 "\n",
        THERMAL_SIM_ENGINE_ID,model,p->timebase.domain,p->step_seconds.numerator,p->step_seconds.denominator,p->total_steps);
    if(n<0||n>=950)return 1;
    uint64_t hash=thermal_sim_hash_bytes(out,(size_t)n);
    int tail=snprintf(out+n,1024-(size_t)n,"checksum %016" PRIx64 "\n",hash);
    if(tail!=26)return 1;
    *length=(size_t)n+26;return 0;
}
static int load(int dir,ThermalSimParticipantPlan *out_plan,ThermalSimParticipantState *out_state,uint64_t *model_hash,uint64_t *disk_hash) {
    char *model=NULL,*manifest=NULL,*checkpoint=NULL;size_t model_n,manifest_n,checkpoint_n;int status=1;
    if(thermal_sim_store_read(dir,"model.rod",&model,&model_n)||thermal_sim_store_read(dir,"plan.txt",&manifest,&manifest_n)||
       thermal_sim_store_read(dir,"checkpoint.txt",&checkpoint,&checkpoint_n))goto done;
    ThermalSimMaterialExperiment e;if(parse_model(model,model_n,&e))goto done;
    char profile[64],engine[65];uint64_t hash,domain,num,den,total;
    if(sscanf(manifest,"thermal-experiment-v1 %63s %64s %" SCNx64 " %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64,
        profile,engine,&hash,&domain,&num,&den,&total)!=7||strcmp(profile,"material-rod-v1")||strcmp(engine,THERMAL_SIM_ENGINE_ID)||
        hash!=thermal_sim_hash_bytes(model,model_n)||total!=e.steps)goto done;
    ThermalSimParticipantPlan p;if(make_plan(&e,domain,num,den,&p))goto done;
    char canonical[1024];size_t canonical_n;
    if(manifest_encode(&p,hash,canonical,&canonical_n)||canonical_n!=manifest_n||memcmp(canonical,manifest,manifest_n))goto done;
    ThermalSimParticipantState s;if(thermal_sim_checkpoint_decode(checkpoint,checkpoint_n,&p,&s,hash))goto done;
    *out_plan=p;*out_state=s;*model_hash=hash;*disk_hash=thermal_sim_hash_bytes(checkpoint,checkpoint_n);status=0;
 done:
    free(model);free(manifest);free(checkpoint);return status;
}
static int observe(const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,FILE *out) {
    double t[CORE_THERMAL_ROD_MAX_CELLS];CoreSimTimeRatio seconds;
    if(thermal_sim_participant_observe(p,s,t)||core_sim_time_point_to_seconds(s->time,&seconds))return 1;
    fprintf(out,"status=ok\nprofile=material-rod-v1\nengine=%s\ncompleted_steps=%" PRIu64 "\ntotal_steps=%" PRIu64 "\ndomain=%" PRIu64 "\nticks=%" PRIu64 "\nticks_per_second=%" PRIu64 "\ntime_seconds=%" PRIu64 "/%" PRIu64 "\n",
        THERMAL_SIM_ENGINE_ID,s->completed_steps,p->total_steps,p->timebase.domain,s->time.ticks,p->timebase.ticks_per_second,seconds.numerator,seconds.denominator);
    for(unsigned i=0;i<p->model.count;++i)fprintf(out,"cell%u_energy_j=%a\ncell%u_temperature_k=%.17g\ncell%u_incoming_j=%a\n",i,s->native.energy_j[i],i,t[i],i,s->cell_exchange_j[i]);
    for(unsigned i=0;i<=p->model.count;++i)fprintf(out,"face%u_transfer_j=%a\n",i,s->faces_j[i]);
    fprintf(out,"source_j=%a\nsink_j=%a\n",s->source_j,s->sink_j);return ferror(out)?1:0;
}
int thermal_sim_durable_create(const char *input,const char *run,uint64_t domain,uint64_t num,uint64_t den,FILE *out,FILE *err) {
    char *bytes=NULL;size_t length;ThermalSimMaterialExperiment e;ThermalSimParticipantPlan p;
    if(thermal_sim_store_read(AT_FDCWD,input,&bytes,&length)||parse_model(bytes,length,&e)||make_plan(&e,domain,num,den,&p)) {
        free(bytes);fputs("experiment: unsupported/invalid model or exact cadence; no run created\n",err);return 2;
    }
    if(mkdir(run,0700)){free(bytes);fputs("experiment: run destination exists or cannot be created\n",err);return 2;}
    int lock=-1,dir=locked_directory(run,1,1,&lock);int status=1;
    if(dir<0){free(bytes);fputs("experiment: initialization failed; preserve incomplete run for inspection\n",err);return 1;}
    uint64_t model_hash=thermal_sim_hash_bytes(bytes,length);char manifest[1024];size_t manifest_n;
    ThermalSimParticipantState state;char *encoded=malloc(THERMAL_SIM_STORE_MAX_BYTES);size_t encoded_n;
    if(!encoded||manifest_encode(&p,model_hash,manifest,&manifest_n)||thermal_sim_participant_init(&p,&state)||
       write_once(dir,"model.rod",bytes,length)||write_once(dir,"plan.txt",manifest,manifest_n)||
       thermal_sim_checkpoint_encode(&p,&state,model_hash,encoded,THERMAL_SIM_STORE_MAX_BYTES,&encoded_n)||
       thermal_sim_store_publish(dir,encoded,encoded_n,0,1,0))goto done;
    /* Flush the new run's entry in its parent as well as the checkpoint directory. */
    int parent=openat(dir,"..",O_RDONLY|O_DIRECTORY);
    if(parent<0)goto done;
    int parent_error=fsync(parent);if(close(parent))parent_error=1;
    if(parent_error)goto done;
    ThermalSimParticipantPlan read_plan;ThermalSimParticipantState read_state;uint64_t mh,dh;
    if(load(dir,&read_plan,&read_state,&mh,&dh))goto done;
    status=observe(&read_plan,&read_state,out);
 done:
    free(encoded);free(bytes);close(lock);close(dir);
    if(status)fputs("experiment: initialization/publication failed; inspect the same run before retry\n",err);
    return status;
}
int thermal_sim_durable_run(const char *run,uint64_t stop,int fault,FILE *out,FILE *err) {
    int lock=-1,dir=locked_directory(run,0,1,&lock);if(dir<0){fputs("experiment: missing/locked/unsafe run\n",err);return 2;}
    ThermalSimParticipantPlan p;ThermalSimParticipantState state;uint64_t model,disk;int status=2;
    char *encoded=NULL;
    if(load(dir,&p,&state,&model,&disk)||stop<state.completed_steps||stop>p.total_steps)goto done;
    encoded=malloc(THERMAL_SIM_STORE_MAX_BYTES);if(!encoded){status=1;goto done;}
    while(state.completed_steps<stop) {
        CoreSimTimeInterval interval;ThermalSimParticipantState candidate;
        if(thermal_sim_participant_interval(&p,state.completed_steps,&interval)||
           thermal_sim_participant_stage(&p,&state,interval,NULL,interval.end,&candidate)){status=1;goto done;}
        size_t n;if(thermal_sim_checkpoint_encode(&p,&candidate,model,encoded,THERMAL_SIM_STORE_MAX_BYTES,&n)){status=1;goto done;}
        int result=thermal_sim_store_publish(dir,encoded,n,disk,0,fault);
        if(result){status=1;fputs(result==2?"experiment: publication uncertain; inspect/resume same run\n":"experiment: publication failed before acceptance\n",err);goto done;}
        ThermalSimParticipantPlan read_plan;ThermalSimParticipantState read_state;uint64_t read_model,read_hash;
        if(load(dir,&read_plan,&read_state,&read_model,&read_hash)||read_hash!=thermal_sim_hash_bytes(encoded,n)) {
            status=1;fputs("experiment: published readback uncertain; inspect same run\n",err);goto done;
        }
        state=read_state;disk=read_hash;
    }
    status=observe(&p,&state,out);
 done:
    free(encoded);close(lock);close(dir);
    if(status)fputs("experiment: refused/failed; accepted checkpoint was not replayed\n",err);
    return status;
}
int thermal_sim_durable_inspect(const char *run,FILE *out,FILE *err) {
    int lock=-1,dir=locked_directory(run,0,0,&lock);if(dir<0){fputs("experiment: missing/locked/unsafe run\n",err);return 2;}
    ThermalSimParticipantPlan p;ThermalSimParticipantState state;uint64_t model,disk;
    int status=load(dir,&p,&state,&model,&disk)?2:observe(&p,&state,out);
    close(lock);close(dir);if(status)fputs("experiment: unsupported/corrupt run refused\n",err);return status;
}
int thermal_sim_durable_snapshot(const char *run,ThermalSimParticipantPlan *plan,ThermalSimParticipantState *state) {
    int lock=-1,dir=locked_directory(run,0,0,&lock);if(dir<0)return 1;
    ThermalSimParticipantPlan p;ThermalSimParticipantState s;uint64_t mh,dh;
    int status=load(dir,&p,&s,&mh,&dh);close(lock);close(dir);
    if(!status){*plan=p;*state=s;}return status;
}
int thermal_sim_durable_export(const char *model,size_t length,const ThermalSimParticipantPlan *p,const ThermalSimParticipantState *s,const char *run) {
    ThermalSimMaterialExperiment e;ThermalSimParticipantPlan check;
    if(!model||!p||!s||parse_model(model,length,&e)||make_plan(&e,p->timebase.domain,p->step_seconds.numerator,p->step_seconds.denominator,&check)||
       memcmp(&check,p,sizeof check)||thermal_sim_participant_validate(p,s))return 1;
    uint64_t hash=thermal_sim_hash_bytes(model,length);char manifest[1024];size_t mn,cn;
    char *checkpoint=malloc(THERMAL_SIM_STORE_MAX_BYTES);if(!checkpoint)return 1;
    int status=1,lock=-1,dir=-1;
    if(manifest_encode(p,hash,manifest,&mn)||thermal_sim_checkpoint_encode(p,s,hash,checkpoint,THERMAL_SIM_STORE_MAX_BYTES,&cn)||mkdir(run,0700))goto finish;
    dir=locked_directory(run,1,1,&lock);if(dir<0)goto finish;
    if(write_once(dir,"model.rod",model,length)||write_once(dir,"plan.txt",manifest,mn)||thermal_sim_store_publish(dir,checkpoint,cn,0,1,0))goto finish;
    int parent=openat(dir,"..",O_RDONLY|O_DIRECTORY);if(parent<0)goto finish;
    int bad=fsync(parent);if(close(parent))bad=1;if(bad)goto finish;
    ThermalSimParticipantPlan rp;ThermalSimParticipantState rs;uint64_t mh,dh;
    if(load(dir,&rp,&rs,&mh,&dh)||memcmp(&rs,s,sizeof rs))goto finish;
    status=0;
finish:
    if(lock>=0)close(lock);if(dir>=0)close(dir);free(checkpoint);return status;
}
