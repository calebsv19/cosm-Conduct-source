#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include "assembly.h"
#include "experiment/durable.h"
#include "workbench/session.h"
#include "thermal_sim_engine.h"
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
/* Staging stays on the destination filesystem. A process exit can strand only
 * a hidden staging name; the requested name is published create-only. */
static int stage_name(const char *path, char stage[4096]) {
 const char *slash = strrchr(path, '/');
 size_t prefix = slash ? (size_t)(slash + 1 - path) : 0;
 if (!path[prefix] || prefix + sizeof(".thermal-XXXXXX") > 4096) return 0;
 memcpy(stage, path, prefix);
 strcpy(stage + prefix, ".thermal-XXXXXX");
 return 1;
}

static int sync_parent(const char *path) {
 char parent[4096];
 if (!stage_name(path, parent)) return 0;
 char *slash = strrchr(parent, '/');
 if (slash) slash[1] = 0;
 else strcpy(parent, ".");
 int fd = open(parent, O_RDONLY | O_DIRECTORY);
 if (fd < 0) return 0;
 int ok = fsync(fd) == 0;
 return close(fd) == 0 && ok;
}

int assembly_write_new(const char *path, const cJSON *j) {
 char stage[4096];
 if (!j || !stage_name(path, stage)) return 0;
 char *text = assembly_print_exact(j);
 if (!text) return 0;
 size_t size = strlen(text);
 int fd = size <= ASM_FILE_BYTES ? mkstemp(stage) : -1;
 if (fd < 0) { free(text); return 0; }
 size_t done = 0;
 while (done < size) {
  ssize_t n = write(fd, text + done, size - done);
  if (n < 0 && errno == EINTR) continue;
  if (n <= 0) break;
  done += (size_t)n;
 }
 free(text);
 int ready = done == size && fsync(fd) == 0;
 if (close(fd)) ready = 0;
 int published = ready && link(stage, path) == 0;
 int removed = unlink(stage) == 0;
 if (!published) return 0;
 return removed && sync_parent(path) ? 1 : ASM_PUBLISHED_UNCONFIRMED;
}
cJSON *assembly_read(const char *path){
 int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);if(fd<0)return NULL;struct stat st;
 if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>ASM_FILE_BYTES){close(fd);return NULL;}
 size_t size=(size_t)st.st_size;char *bytes=calloc(size+1,1);if(!bytes){close(fd);return NULL;}size_t done=0;
 while(done<size){ssize_t n=read(fd,bytes+done,size-done);if(n<=0)break;done+=(size_t)n;}close(fd);
 cJSON *j=NULL;if(done==size&&!memchr(bytes,0,size)&&!strstr(bytes,"\\u0000"))j=cJSON_ParseWithLengthOpts(bytes,size+1,NULL,1);free(bytes);return j;
}
static int object(const cJSON *j,const char *const *keys,unsigned count){if(!cJSON_IsObject(j)||cJSON_GetArraySize(j)!=(int)count)return 0;for(unsigned i=0;i<count;i++){unsigned n=0;for(const cJSON *p=j->child;p;p=p->next)n+=!strcmp(p->string,keys[i]);if(n!=1)return 0;}return 1;}
static uint64_t hash(const char *text){uint64_t h=UINT64_C(14695981039346656037);for(const unsigned char *p=(const unsigned char *)text;*p;p++){h^=*p;h*=UINT64_C(1099511628211);}return h;}
static cJSON *envelope(cJSON *payload,const char *kind){char *bytes=cJSON_PrintUnformatted(payload);if(!bytes){cJSON_Delete(payload);return NULL;}char sum[32];snprintf(sum,sizeof sum,"%016llx",(unsigned long long)hash(bytes));free(bytes);cJSON *j=cJSON_CreateObject();cJSON_AddStringToObject(j,"schema",kind);cJSON_AddItemToObject(j,"payload",payload);cJSON_AddStringToObject(j,"checksum_fnv1a64",sum);return j;}
static const cJSON *unwrap(const cJSON *j,const char *kind){const char *keys[]={"schema","payload","checksum_fnv1a64"};if(!object(j,keys,3))return NULL;const cJSON *schema=cJSON_GetObjectItemCaseSensitive(j,"schema"),*sum=cJSON_GetObjectItemCaseSensitive(j,"checksum_fnv1a64"),*payload=cJSON_GetObjectItemCaseSensitive(j,"payload");if(!cJSON_IsString(schema)||strcmp(schema->valuestring,kind)||!cJSON_IsString(sum))return NULL;char *bytes=cJSON_PrintUnformatted(payload);if(!bytes)return NULL;char expected[32];snprintf(expected,sizeof expected,"%016llx",(unsigned long long)hash(bytes));free(bytes);return strcmp(expected,sum->valuestring)?NULL:payload;}
static void value(cJSON *row,double d){char text[64];snprintf(text,sizeof text,"%a",d);cJSON_AddItemToArray(row,cJSON_CreateString(text));}
static int real(const cJSON *j,double *out){if(!cJSON_IsString(j)||strlen(j->valuestring)>63)return 0;char *end;errno=0;double d=strtod(j->valuestring,&end);if(errno||end==j->valuestring||*end||!isfinite(d))return 0;*out=d;return 1;}
static cJSON *trace_json(const AssemblyTrace *t){
 cJSON *j=cJSON_CreateObject();cJSON_AddItemToObject(j,"scenario",assembly_json(&t->scenario));cJSON_AddStringToObject(j,"engine",t->engine);if(t->scenario.cycle){char digest[17];assembly_scenario_digest(&t->scenario,digest);cJSON_AddStringToObject(j,"scenario_digest_fnv1a64",digest);cJSON_AddItemToObject(j,"spatial",assembly_spatial(&t->scenario));cJSON_AddNumberToObject(j,"next_step",t->count-1);}
 cJSON *rows=cJSON_AddArrayToObject(j,"samples");unsigned cells=0;for(unsigned i=0;i<t->scenario.layers;i++)cells+=t->scenario.layer[i].cells;
 for(unsigned i=0;i<t->count;i++){cJSON *row=cJSON_CreateArray();const AssemblySample *s=&t->sample[i];for(unsigned n=0;n<cells;n++)value(row,s->temperature_k[n]);for(unsigned n=0;n<cells;n++)value(row,s->energy_j[n]);for(unsigned n=0;n<=cells;n++)value(row,s->faces_j[n]);value(row,s->source_j);value(row,s->sink_j);cJSON_AddItemToArray(rows,row);}return j;
}
static int parse_trace(const cJSON *j,AssemblyTrace *t,int complete){
 const char *keys[]={"scenario","engine","samples","scenario_digest_fnv1a64","spatial","next_step"};if(!assembly_parse(cJSON_GetObjectItemCaseSensitive(j,"scenario"),&t->scenario)||!object(j,keys,t->scenario.cycle?6:3))return 0;
 if(t->scenario.cycle){char digest[17];assembly_scenario_digest(&t->scenario,digest);const cJSON *d=cJSON_GetObjectItemCaseSensitive(j,"scenario_digest_fnv1a64");cJSON *spatial=assembly_spatial(&t->scenario);int ok=cJSON_IsString(d)&&!strcmp(d->valuestring,digest)&&cJSON_Compare(spatial,cJSON_GetObjectItemCaseSensitive(j,"spatial"),1);cJSON_Delete(spatial);if(!ok)return 0;}
 const cJSON *engine=cJSON_GetObjectItemCaseSensitive(j,"engine"),*rows=cJSON_GetObjectItemCaseSensitive(j,"samples");if(!cJSON_IsString(engine)||strlen(engine->valuestring)!=64||strspn(engine->valuestring,"0123456789abcdef")!=64||!cJSON_IsArray(rows))return 0;strcpy(t->engine,engine->valuestring);
 int count=cJSON_GetArraySize(rows);if(count<1||count>(int)t->scenario.steps+1||(complete&&count!=(int)t->scenario.steps+1))return 0;t->count=(unsigned)count;if(t->scenario.cycle){const cJSON *n=cJSON_GetObjectItemCaseSensitive(j,"next_step");if(!cJSON_IsNumber(n)||n->valuedouble!=count-1)return 0;}
 ThermalSimParticipantPlan p;if(!assembly_compile(&t->scenario,1,&p))return 0;CoreThermalRodState initial;if(core_thermal_material_rod_init(&p.model,p.initial_k,&initial))return 0;
 for(unsigned i=0;i<t->count;i++){
  const cJSON *row=cJSON_GetArrayItem(rows,(int)i);if(!cJSON_IsArray(row)||cJSON_GetArraySize(row)!=(int)(3*p.model.count+3))return 0;unsigned pos=0;AssemblySample *s=&t->sample[i];
  for(unsigned n=0;n<p.model.count;n++)if(!real(cJSON_GetArrayItem(row,(int)pos++),&s->temperature_k[n]))return 0;
  for(unsigned n=0;n<p.model.count;n++)if(!real(cJSON_GetArrayItem(row,(int)pos++),&s->energy_j[n]))return 0;
  for(unsigned n=0;n<=p.model.count;n++)if(!real(cJSON_GetArrayItem(row,(int)pos++),&s->faces_j[n]))return 0;
  if(!real(cJSON_GetArrayItem(row,(int)pos++),&s->source_j)||!real(cJSON_GetArrayItem(row,(int)pos++),&s->sink_j))return 0;
  double prescribed_source[ASM_CELLS],prescribed_sink[ASM_CELLS];assembly_cycle_integral(&t->scenario,i,prescribed_source,prescribed_sink);double expected_source=0,expected_sink=0,scale=1;
  for(unsigned n=0;n<p.model.count;n++){
   CoreThermalProperties material;if(core_thermal_material_evaluate(&p.model.material[n],s->temperature_k[n],&material))return 0;
   double expected=p.model.area_m2*p.model.width_m[n]*material.enthalpy_j_per_m3;
   double tolerance=8192*DBL_EPSILON*fmax(1,fabs(expected)+fabs(s->energy_j[n]))*(i+1);
   if(fabs(expected-s->energy_j[n])>tolerance)return 0;
   double residual=s->energy_j[n]-initial.energy_j[n]-(prescribed_source[n]-prescribed_sink[n])-s->faces_j[n]+s->faces_j[n+1];
   scale+=fabs(initial.energy_j[n])+fabs(s->energy_j[n])+fabs((prescribed_source[n]-prescribed_sink[n]))+fabs(s->faces_j[n])+fabs(s->faces_j[n+1]);
   if(fabs(residual)>8192*DBL_EPSILON*scale*(i+1))return 0;
   expected_source+=prescribed_source[n];expected_sink+=prescribed_sink[n];
  }
  if(fabs(expected_source-s->source_j)>8192*DBL_EPSILON*fmax(scale,fabs(expected_source))*(i+1)||fabs(expected_sink-s->sink_j)>8192*DBL_EPSILON*fmax(scale,fabs(expected_sink))*(i+1))return 0;
  if(i==0){for(unsigned n=0;n<=p.model.count;n++)if(s->faces_j[n])return 0;if(s->source_j||s->sink_j)return 0;}
 }
 return 1;
}
int assembly_export_result(const AssemblySession *s,const char *path){
 if(!assembly_complete(&s->trace))return 0;cJSON *payload=cJSON_CreateObject();cJSON_AddItemToObject(payload,"trace",trace_json(&s->trace));cJSON_AddItemToObject(payload,"reference",assembly_comparable(&s->trace,&s->reference)?trace_json(&s->reference):cJSON_CreateNull());cJSON *j=envelope(payload,s->trace.scenario.cycle||(assembly_comparable(&s->trace,&s->reference)&&s->reference.scenario.cycle)?"thermal-assembly-result-v2-observations-only":"thermal-assembly-result-v1-observations-only");int ok=assembly_write_new(path,j);cJSON_Delete(j);return ok;
}
int assembly_replay_result(AssemblySession *s,const char *path){
 cJSON *j=assembly_read(path);const cJSON *payload=unwrap(j,"thermal-assembly-result-v1-observations-only");if(!payload)payload=unwrap(j,"thermal-assembly-result-v2-observations-only");const char *keys[]={"trace","reference"};AssemblyTrace *t=calloc(2,sizeof(*t));int ok=0;
 if(t&&object(payload,keys,2)&&parse_trace(cJSON_GetObjectItemCaseSensitive(payload,"trace"),&t[0],1)){
  const cJSON *ref=cJSON_GetObjectItemCaseSensitive(payload,"reference");ok=cJSON_IsNull(ref)||(parse_trace(ref,&t[1],1)&&assembly_comparable(&t[0],&t[1]));
  if(ok){s->trace=t[0];s->reference=t[1];s->running=0;s->replay=1;}
 }free(t);cJSON_Delete(j);return ok;
}
static int write_cycle(const AssemblySession *s,const char *path);

static int write_checkpoint(const AssemblySession *s,const char *path){
 if(s->trace.scenario.cycle)return write_cycle(s,path);char model[131072];if(thermal_workbench_model_text(&s->plan,model,sizeof model)||thermal_sim_durable_export(model,strlen(model),&s->plan,&s->state,path))return 0;
 cJSON *payload=cJSON_CreateObject();cJSON_AddItemToObject(payload,"trace",trace_json(&s->trace));cJSON *j=envelope(payload,"thermal-assembly-checkpoint-v1");char file[4096];int n=snprintf(file,sizeof file,"%s/assembly.json",path);int ok=n>0&&(size_t)n<sizeof file&&j&&assembly_write_new(file,j)==1;cJSON_Delete(j);return ok;
}
int assembly_open_checkpoint(AssemblySession *s,const char *path){
 char file[4096];int n=snprintf(file,sizeof file,"%s/assembly.json",path);if(n<=0||(size_t)n>=sizeof file)return 0;cJSON *j=assembly_read(file);const cJSON *cycle=unwrap(j,"thermal-assembly-checkpoint-v2");
 if(cycle){const char *ck[]={"trace","domain"};AssemblyTrace *t=calloc(1,sizeof(*t));const cJSON *domain=cJSON_GetObjectItemCaseSensitive(cycle,"domain");int ok=0;struct stat st;
  if(t&&!lstat(path,&st)&&S_ISDIR(st.st_mode)&&object(cycle,ck,2)&&cJSON_IsString(domain)&&strlen(domain->valuestring)==16&&strspn(domain->valuestring,"0123456789abcdef")==16&&parse_trace(cJSON_GetObjectItemCaseSensitive(cycle,"trace"),t,0)&&t->scenario.cycle&&!strcmp(t->engine,THERMAL_SIM_ENGINE_ID)){
   uint64_t d=strtoull(domain->valuestring,NULL,16);ThermalSimParticipantPlan p;ThermalSimParticipantState state;if(d&&assembly_compile(&t->scenario,d,&p)&&!thermal_sim_participant_init(&p,&state)){
    const AssemblySample *last=&t->sample[t->count-1];state.completed_steps=t->count-1;state.time.ticks=state.completed_steps*p.step_ticks;state.source_j=last->source_j;state.sink_j=last->sink_j;memcpy(state.native.energy_j,last->energy_j,p.model.count*sizeof(double));memcpy(state.faces_j,last->faces_j,(p.model.count+1)*sizeof(double));s->trace=*t;s->plan=p;s->state=state;s->reference.count=0;s->running=s->replay=0;s->diagnostic[0]=0;ok=1;
   }
  }free(t);cJSON_Delete(j);return ok;
 }
 const cJSON *payload=unwrap(j,"thermal-assembly-checkpoint-v1");const char *keys[]={"trace"};AssemblyTrace *t=calloc(1,sizeof(*t));ThermalSimParticipantPlan p,compiled;ThermalSimParticipantState state;int ok=0;
 if(t&&object(payload,keys,1)&&parse_trace(cJSON_GetObjectItemCaseSensitive(payload,"trace"),t,0)&&!strcmp(t->engine,THERMAL_SIM_ENGINE_ID)&&!thermal_sim_durable_snapshot(path,&p,&state)&&assembly_compile(&t->scenario,p.timebase.domain,&compiled)&&!memcmp(&p,&compiled,sizeof p)&&state.completed_steps+1==t->count){
  const AssemblySample *last=&t->sample[t->count-1];ok=last->source_j==state.source_j&&last->sink_j==state.sink_j;
  for(unsigned cell=0;cell<p.model.count;cell++)ok&=last->energy_j[cell]==state.native.energy_j[cell];for(unsigned face=0;face<=p.model.count;face++)ok&=last->faces_j[face]==state.faces_j[face];
  if(ok){s->plan=p;s->state=state;s->trace=*t;s->reference.count=0;s->running=s->replay=0;}
 }free(t);cJSON_Delete(j);return ok;
}

static int write_cycle(const AssemblySession *s,const char *path){
 if(mkdir(path,0700))return 0;cJSON *payload=cJSON_CreateObject();cJSON_AddItemToObject(payload,"trace",trace_json(&s->trace));char domain[17];snprintf(domain,sizeof domain,"%016llx",(unsigned long long)s->plan.timebase.domain);cJSON_AddStringToObject(payload,"domain",domain);cJSON *j=envelope(payload,"thermal-assembly-checkpoint-v2");char file[4096];int n=snprintf(file,sizeof file,"%s/assembly.json",path);int ok=n>0&&(size_t)n<sizeof file&&j&&assembly_write_new(file,j)==1;cJSON_Delete(j);if(!ok){rmdir(path);return 0;}return 1;
}

int assembly_save_checkpoint(const AssemblySession *s, const char *path) {
 char stage[4096], run[4096];
 if (s->replay || !stage_name(path, stage) ||
     strlen(stage) + sizeof("/run") > sizeof(run) || !mkdtemp(stage)) return 0;
 snprintf(run, sizeof(run), "%s/run", stage);
 int published = 0;
 if (write_checkpoint(s, run)) {
  // assembly.json is the last child. Confirm the entire staged directory.
  int fd = open(run, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
  if (fd >= 0) {
   int ready = fsync(fd) == 0;
   if (close(fd)) ready = 0;
   if (ready) {
#ifdef __APPLE__
    published = renamex_np(run, path, RENAME_EXCL) == 0;
#elif defined(__linux__)
    published = renameat2(AT_FDCWD, run, AT_FDCWD, path, RENAME_NOREPLACE) == 0;
#endif
   }
  }
 }
 if (!published) {
  int fd = open(run, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
  if (fd >= 0) {
   const char *parts[] = {"assembly.json", "model.rod", "plan.txt", "checkpoint.txt", ".lock"};
   for (size_t i = 0; i < sizeof(parts)/sizeof(parts[0]); ++i) unlinkat(fd, parts[i], 0);
   close(fd);
   rmdir(run);
  }
 }
 int removed = rmdir(stage) == 0;
 if (!published) return 0;
 return removed && sync_parent(path) ? 1 : ASM_PUBLISHED_UNCONFIRMED;
}

int assembly_cycle_save(const AssemblySession *s, const char *path) {
 return s->trace.scenario.cycle && assembly_save_checkpoint(s, path);
}
