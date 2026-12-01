#ifndef THERMAL_ASSEMBLY_H
#define THERMAL_ASSEMBLY_H
#include "thermal_sim/participant.h"
#include "cJSON.h"
#define ASM_PHASES 8
#define ASM_LAYERS 4
#define ASM_CELLS 64
#define ASM_STEPS 1000
#define ASM_REQUEST_BYTES 65536
#define ASM_FILE_BYTES (16*1024*1024)
typedef struct {
 char id[48],source[160];
 unsigned cells;
 double thickness_m,min_k,max_k,cv_min,cv_max,k_min,k_max,initial_k,power_w,contact_left;
} AssemblyLayer;
/* kind 0 insulation,1 prescribed surface T,2 ambient with authored film h. */
typedef struct {unsigned kind;double temperature_k,h_w_m2_k,contact_m2_k_w;} AssemblyEnd;
typedef struct {
 char name[96];unsigned layers,steps;
 unsigned cycle,phases;char assembly_id[48],axis[24];
 struct {unsigned end_step;double power_w[ASM_LAYERS];} phase[ASM_PHASES];
 uint64_t step_num,step_den;
 double area_m2;AssemblyLayer layer[ASM_LAYERS];AssemblyEnd end[2];
} AssemblyScenario;
typedef struct {
 double temperature_k[ASM_CELLS],energy_j[ASM_CELLS],faces_j[ASM_CELLS+1];
 double source_j,sink_j;
} AssemblySample;
typedef struct {AssemblyScenario scenario;char engine[65];unsigned count;AssemblySample sample[ASM_STEPS+1];} AssemblyTrace;
typedef struct {
 struct ReceiverReportAttachment *report;
 AssemblyTrace trace,reference;
 ThermalSimParticipantPlan plan;ThermalSimParticipantState state;
 cJSON *study;int study_pid,study_fd,study_busy,study_success,study_focus;char *study_buffer;size_t study_bytes;double study_deadline;
 char study_request[4096],study_operation[24],study_message[256];
 cJSON *heated_document;unsigned heated_sample,heated_cell,heated_case,heated_provenance,heated_focus;
 uint64_t revision;char instance[32],diagnostic[160];int running,replay,human_draft;
} AssemblySession;
void study_close(AssemblySession *session);
void study_poll(AssemblySession *session);
cJSON *study_inspect(AssemblySession *session);
int study_command(AssemblySession *session,const char *op,const cJSON *args);
int heated_open(AssemblySession *session,const char *path);
int heated_select(AssemblySession *session,const cJSON *args);
cJSON *heated_inspect(const AssemblySession *session);
int assembly_cycle_valid(const AssemblyScenario *s);
void assembly_cycle_power(const AssemblyScenario *s,unsigned step,double *out);
void assembly_cycle_integral(const AssemblyScenario *s,unsigned steps,double *source,double *sink);
int assembly_cycle_stage(AssemblySession *s,const ThermalSimParticipantState *old,ThermalSimParticipantState *out);
cJSON *assembly_spatial(const AssemblyScenario *s);
void assembly_scenario_digest(const AssemblyScenario *s,char out[17]);
int assembly_cycle_save(const AssemblySession *s,const char *path);
int assembly_parse(const cJSON *json,AssemblyScenario *out);
cJSON *assembly_json(const AssemblyScenario *scenario);
int assembly_compile(const AssemblyScenario *scenario,uint64_t domain,ThermalSimParticipantPlan *out);
void assembly_example(unsigned index,AssemblyScenario *out);
int assembly_replace(AssemblySession *session,const AssemblyScenario *scenario);
int assembly_advance(AssemblySession *session,unsigned steps);
int assembly_complete(const AssemblyTrace *trace);
int assembly_comparable(const AssemblyTrace *a,const AssemblyTrace *b);
double assembly_mean(const AssemblyTrace *trace,unsigned sample,unsigned layer);
cJSON *assembly_comparison(const AssemblyTrace *a,const AssemblyTrace *b);
void assembly_init(AssemblySession *session);
cJSON *assembly_inspect(const AssemblySession *session,unsigned sample);
/* All GUI, native CLI and MCP requests use this revision/instance guarded dispatcher. */
cJSON *assembly_dispatch(AssemblySession *session,const cJSON *request);
cJSON *assembly_request(AssemblySession *session,const char *op,cJSON *args);
char *assembly_print_exact(const cJSON *json);
enum { ASM_PUBLISHED_UNCONFIRMED = 2 };
int assembly_write_new(const char *path,const cJSON *json);
cJSON *assembly_read(const char *path);
int assembly_save_checkpoint(const AssemblySession *session,const char *path);
int assembly_open_checkpoint(AssemblySession *session,const char *path);
int assembly_export_result(const AssemblySession *session,const char *path);
int assembly_replay_result(AssemblySession *session,const char *path);
/* Socket/stdio use newline-delimited native JSON; no external network listener. */
char *assembly_message(AssemblySession *session,const char *bytes,size_t length);
const char *assembly_control_profile(void);
int assembly_control_endpoint(char *path,size_t size);
char *assembly_control_message(AssemblySession *session,const char *input,size_t length);
int assembly_socket_open(const char *path);
void assembly_socket_poll(int listener,AssemblySession *session);
void assembly_socket_close(int listener,const char *path);
#endif
