#define _DARWIN_C_SOURCE
#include "report_attachment.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
#define REPORT_BYTES (8*1024*1024)
static const cJSON *get(const cJSON *j,const char *k){return cJSON_GetObjectItemCaseSensitive(j,k);}
static int hash(const cJSON *j){return cJSON_IsString(j)&&strlen(j->valuestring)==64&&strspn(j->valuestring,"0123456789abcdef")==64;}
static int whole(const cJSON *j,unsigned max){return cJSON_IsNumber(j)&&isfinite(j->valuedouble)&&j->valuedouble>=0&&j->valuedouble<=max&&floor(j->valuedouble)==j->valuedouble;}
static int keys(const cJSON *j,const char *names){if(!cJSON_IsObject(j))return 0;for(const cJSON *p=j->child;p;p=p->next){char token[96];snprintf(token,sizeof token,"|%s|",p->string);if(!strstr(names,token))return 0;for(const cJSON *q=j->child;q!=p;q=q->next)if(!strcmp(p->string,q->string))return 0;}return 1;}
static double clock_s(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static cJSON *bridge(char *operation,char *a,char *b,char *c,char *d){
 int fds[2];if(pipe(fds))return NULL;posix_spawn_file_actions_t actions;posix_spawn_file_actions_init(&actions);posix_spawn_file_actions_adddup2(&actions,fds[1],STDOUT_FILENO);posix_spawn_file_actions_addclose(&actions,fds[0]);posix_spawn_file_actions_addclose(&actions,fds[1]);posix_spawn_file_actions_addopen(&actions,STDIN_FILENO,"/dev/null",O_RDONLY,0);posix_spawn_file_actions_addopen(&actions,STDERR_FILENO,"/dev/null",O_WRONLY,0);
 char *argv[]={THERMAL_HEATED_PYTHON,"-B",THERMAL_REPORT_TOOL,operation,a,b,c,d,NULL};pid_t pid;int error=posix_spawn(&pid,argv[0],&actions,NULL,argv,environ);posix_spawn_file_actions_destroy(&actions);close(fds[1]);if(error){close(fds[0]);return NULL;}
 char *data=malloc(REPORT_BYTES+1);size_t used=0;int ok=data!=NULL,eof=0;double deadline=clock_s()+4;fcntl(fds[0],F_SETFL,O_NONBLOCK);
 while(ok&&!eof){double remaining=deadline-clock_s();if(remaining<=0){ok=0;break;}struct pollfd p={fds[0],POLLIN|POLLHUP,0};int ready=poll(&p,1,(int)(remaining*1000)+1);if(ready<0&&errno==EINTR)continue;if(ready<=0){ok=0;break;}ssize_t n=read(fds[0],data+used,REPORT_BYTES-used);if(n>0){used+=(size_t)n;if(used==REPORT_BYTES)ok=0;}else if(!n)eof=1;else if(errno!=EAGAIN&&errno!=EINTR)ok=0;}
 close(fds[0]);if(!ok)kill(pid,SIGKILL);int status=0;while(waitpid(pid,&status,0)<0&&errno==EINTR){}cJSON *value=NULL;if(ok&&WIFEXITED(status)&&!WEXITSTATUS(status)){data[used]=0;const char *end=NULL;value=cJSON_ParseWithLengthOpts(data,used+1,&end,1);}free(data);return value;
}
static int valid(const cJSON *j){
 const cJSON *schema=get(j,"schema"),*rows=get(j,"rows"),*coverage=get(j,"coverage");
 if(!cJSON_IsString(schema)||strcmp(schema->valuestring,"thermal-native-report-view-v1")||!hash(get(j,"manifest_sha256"))||!cJSON_IsFalse(get(j,"native_verified_result"))||!cJSON_IsString(get(j,"evidence_class"))||strcmp(get(j,"evidence_class")->valuestring,"external")||!cJSON_IsString(get(j,"path"))||strlen(get(j,"path")->valuestring)>4000||!cJSON_IsArray(rows))return 0;
 int count=cJSON_GetArraySize(rows);if(count<2||count>6501||!whole(get(coverage,"expected_observations"),6501))return 0;
 const cJSON *state=get(coverage,"status");if(!cJSON_IsString(state)||(strcmp(state->valuestring,"complete")&&strcmp(state->valuestring,"partial")))return 0;
 double previous=-1;for(int i=0;i<count;i++){const cJSON *r=cJSON_GetArrayItem(rows,i);if(!cJSON_IsArray(r)||cJSON_GetArraySize(r)!=13)return 0;for(int k=0;k<12;k++){const cJSON *v=cJSON_GetArrayItem(r,k);if(!cJSON_IsNumber(v)||!isfinite(v->valuedouble))return 0;}if(!whole(cJSON_GetArrayItem(r,0),256000)||cJSON_GetArrayItem(r,0)->valuedouble<=previous||cJSON_GetArrayItem(r,2)->valuedouble<=0)return 0;previous=cJSON_GetArrayItem(r,0)->valuedouble;}
 return 1;
}
uint64_t receiver_report_revision(const AssemblySession *s){return s->report?s->report->revision:1;}
static int adopt(AssemblySession *s,cJSON *j){if(!valid(j)){cJSON_Delete(j);return 0;}ReceiverReportAttachment *a=s->report;if(!a){a=calloc(1,sizeof *a);if(!a){cJSON_Delete(j);return 0;}a->revision=1;s->report=a;}cJSON_Delete(a->document);a->document=j;a->sample=(unsigned)cJSON_GetArraySize(get(j,"rows"))-1;a->cell=0;a->focus=1;a->revision++;snprintf(a->message,sizeof a->message,"External frozen observations; no simulation mutation or solve.");return 1;}
int receiver_report_open(AssemblySession *s,const char *path,const char *sha){if(!path||!path[0]||strlen(path)>4000)return 0;return adopt(s,bridge("open",(char *)path,(char *)(sha?sha:"human-selected"),NULL,NULL));}
int receiver_report_example(AssemblySession *s,unsigned index){if(index>3)return 0;char n[16];snprintf(n,sizeof n,"%u",index);return adopt(s,bridge("example",n,NULL,NULL,NULL));}
void receiver_report_close(AssemblySession *s){if(s->report){cJSON_Delete(s->report->document);free(s->report);s->report=NULL;}}
cJSON *receiver_report_inspect(const AssemblySession *s){
 const ReceiverReportAttachment *a=s->report;cJSON *j=cJSON_CreateObject();cJSON_AddBoolToObject(j,"loaded",a&&a->document);cJSON_AddNumberToObject(j,"report_revision",(double)receiver_report_revision(s));cJSON_AddBoolToObject(j,"visible",a&&a->focus);cJSON_AddBoolToObject(j,"native_verified_result",0);if(!a||!a->document)return j;
 const cJSON *doc=a->document,*rows=get(doc,"rows");const char *fields[]={"profile","case","manifest_sha256","provenance","coverage","heater_off_time","reference_k","capacity_j_k","initial_energy_j"};for(unsigned i=0;i<sizeof fields/sizeof *fields;i++)cJSON_AddItemToObject(j,fields[i],cJSON_Duplicate(get(doc,fields[i]),1));
 cJSON_AddNumberToObject(j,"sample_count",cJSON_GetArraySize(rows));cJSON_AddNumberToObject(j,"sample",a->sample);cJSON_AddNumberToObject(j,"cell",a->cell);cJSON_AddItemToObject(j,"selected",cJSON_Duplicate(cJSON_GetArrayItem(rows,(int)a->sample),1));
 cJSON *graph=cJSON_AddArrayToObject(j,"display_samples");unsigned count=(unsigned)cJSON_GetArraySize(rows);unsigned n=count<33?count:33;for(unsigned i=0;i<n;i++){unsigned at=i*(count-1)/(n-1);cJSON_AddItemToArray(graph,cJSON_Duplicate(cJSON_GetArrayItem(rows,(int)at),1));}return j;
}
cJSON *receiver_report_dispatch(AssemblySession *s,const cJSON *request){
 const char *op=get(request,"op")->valuestring;const cJSON *args=get(request,"args");const char *error=NULL;int ok=0;cJSON *exported=NULL;
 if(!strcmp(op,"report_inspect")){ok=keys(args,"");}
 else if(!cJSON_IsString(get(request,"instance"))||strcmp(get(request,"instance")->valuestring,s->instance)||!whole(get(args,"expected_report_revision"),900719925)||get(args,"expected_report_revision")->valuedouble!=(double)receiver_report_revision(s))error="stale_report_revision_or_instance";
 else if(!strcmp(op,"report_open")){const cJSON *p=get(args,"path"),*sha=get(args,"manifest_sha256");ok=keys(args,"|path||manifest_sha256||expected_report_revision|")&&cJSON_IsString(p)&&hash(sha)&&receiver_report_open(s,p->valuestring,sha->valuestring);}
 else if(!strcmp(op,"report_example")){const cJSON *index=get(args,"index");ok=keys(args,"|index||expected_report_revision|")&&whole(index,3)&&receiver_report_example(s,(unsigned)index->valuedouble);}
 else if(!strcmp(op,"report_select")){
  ReceiverReportAttachment *a=s->report;const cJSON *sample=get(args,"sample"),*cell=get(args,"cell"),*visible=get(args,"visible");ok=a&&a->document&&keys(args,"|sample||cell||visible||expected_report_revision|")&&(!sample||whole(sample,(unsigned)cJSON_GetArraySize(get(a->document,"rows"))-1))&&(!cell||whole(cell,1))&&(!visible||cJSON_IsBool(visible));
  if(ok){if(sample)a->sample=(unsigned)sample->valuedouble;if(cell)a->cell=(unsigned)cell->valuedouble;if(visible)a->focus=cJSON_IsTrue(visible);a->revision++;}
 }else if(!strcmp(op,"report_export")){
  ReceiverReportAttachment *a=s->report;const cJSON *p=get(args,"path"),*through=get(args,"through_sample");ok=a&&a->document&&cJSON_IsString(p)&&p->valuestring[0]&&strlen(p->valuestring)<=4000&&keys(args,"|path||through_sample||expected_report_revision|")&&(!through||whole(through,(unsigned)cJSON_GetArraySize(get(a->document,"rows"))-1));
  if(ok){char n[24];snprintf(n,sizeof n,"%u",through?(unsigned)through->valuedouble:a->sample);exported=bridge("export",get(a->document,"path")->valuestring,get(a->document,"manifest_sha256")->valuestring,p->valuestring,n);ok=exported!=NULL;}
 }
 cJSON *reply=cJSON_CreateObject();cJSON_AddBoolToObject(reply,"ok",ok&&!error);cJSON_AddNumberToObject(reply,"revision",(double)s->revision);cJSON_AddStringToObject(reply,"instance",s->instance);if(!ok||error)cJSON_AddStringToObject(reply,"error",error?error:"report_refused_view_and_simulation_retained");cJSON_AddItemToObject(reply,"report",receiver_report_inspect(s));if(exported)cJSON_AddItemToObject(reply,"export",exported);return reply;
}
