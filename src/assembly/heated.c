#define _DARWIN_C_SOURCE
#include "assembly.h"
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
static const cJSON *get(const cJSON *j,const char *k){return cJSON_GetObjectItemCaseSensitive(j,k);}
static int text(const cJSON *j,size_t n){return cJSON_IsString(j)&&j->valuestring[0]&&strlen(j->valuestring)<=n;}
static int real(const cJSON *j){return cJSON_IsNumber(j)&&isfinite(j->valuedouble);}
static int whole(const cJSON *j,double lo,double hi){return real(j)&&j->valuedouble>=lo&&j->valuedouble<=hi&&floor(j->valuedouble)==j->valuedouble;}
static int vector(const cJSON *j,unsigned count){if(!cJSON_IsArray(j)||cJSON_GetArraySize(j)!=(int)count)return 0;for(unsigned i=0;i<count;i++)if(!real(cJSON_GetArrayItem(j,(int)i)))return 0;return 1;}
static int hash(const cJSON *j){return text(j,64)&&strlen(j->valuestring)==64&&strspn(j->valuestring,"0123456789abcdef")==64;}
static double seconds(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+1e-9*t.tv_nsec;}
static cJSON *load(const char *path){
 int pipefd[2];if(pipe(pipefd))return NULL;posix_spawn_file_actions_t actions;posix_spawn_file_actions_init(&actions);
 posix_spawn_file_actions_adddup2(&actions,pipefd[1],STDOUT_FILENO);posix_spawn_file_actions_addclose(&actions,pipefd[0]);posix_spawn_file_actions_addclose(&actions,pipefd[1]);
 posix_spawn_file_actions_addopen(&actions,STDIN_FILENO,"/dev/null",O_RDONLY,0);posix_spawn_file_actions_addopen(&actions,STDERR_FILENO,"/dev/null",O_WRONLY,0);
 char *argv[]={THERMAL_HEATED_PYTHON,"-B",THERMAL_HEATED_TOOL,"inspect",(char *)path,NULL};pid_t pid;
 int error=posix_spawn(&pid,argv[0],&actions,NULL,argv,environ);posix_spawn_file_actions_destroy(&actions);close(pipefd[1]);if(error){close(pipefd[0]);return NULL;}
 fcntl(pipefd[0],F_SETFL,O_NONBLOCK);char *buffer=calloc(ASM_REQUEST_BYTES+1,1);size_t used=0;int eof=0,ok=buffer!=NULL;double deadline=seconds()+6;
 while(ok&&!eof){double left=deadline-seconds();if(left<=0){ok=0;break;}struct pollfd pollfd={pipefd[0],POLLIN|POLLHUP,0};int ready=poll(&pollfd,1,(int)(left*1000)+1);if(ready<0&&errno==EINTR)continue;if(ready<=0){ok=0;break;}
  ssize_t n=read(pipefd[0],buffer+used,ASM_REQUEST_BYTES-used);if(n>0){used+=(size_t)n;if(used==ASM_REQUEST_BYTES)ok=0;}else if(n==0)eof=1;else if(errno!=EAGAIN&&errno!=EINTR)ok=0;
 }
 close(pipefd[0]);int status=0;pid_t done=0;while(ok&&(done=waitpid(pid,&status,WNOHANG))==0&&seconds()<deadline){struct pollfd none={-1,0,0};poll(&none,0,2);}if(done==0){kill(pid,SIGKILL);waitpid(pid,&status,0);ok=0;}if(done<0)ok=0;
 cJSON *root=ok&&WIFEXITED(status)&&WEXITSTATUS(status)==0?cJSON_ParseWithLengthOpts(buffer,used+1,NULL,1):NULL;free(buffer);
 cJSON *document=NULL;if(cJSON_IsTrue(get(root,"ok")))document=cJSON_DetachItemFromObjectCaseSensitive(root,"inspection");cJSON_Delete(root);return document;
}
static int valid(const cJSON *j){
 const cJSON *schema=get(j,"schema"),*geometry=get(j,"geometry"),*samples=get(j,"samples"),*provenance=get(j,"provenance");
 if(!text(schema,40)||strcmp(schema->valuestring,"thermal-heated-inspection-v1")||!text(get(j,"name"),95)||!hash(get(j,"experiment_sha256"))||!real(get(j,"magnification"))||get(j,"magnification")->valuedouble<=0||get(j,"magnification")->valuedouble>1e6||!cJSON_IsArray(geometry)||!cJSON_IsArray(samples))return 0;
 unsigned cells=(unsigned)cJSON_GetArraySize(geometry),count=(unsigned)cJSON_GetArraySize(samples);if(cells<1||cells>8||count<1||count>16)return 0;
 const char *hashes[]={"electrical_sha256","electrical_plan","thermal_engine","structural_binary_sha256","structural_host_sha256","request_sha256","allocation_sha256"};for(unsigned i=0;i<7;i++)if(!hash(get(provenance,hashes[i])))return 0;
 double end=0;for(unsigned i=0;i<cells;i++){const cJSON *g=cJSON_GetArrayItem(geometry,(int)i);if(!text(get(g,"cell_id"),63)||!text(get(g,"member"),63)||!real(get(g,"begin_m"))||!real(get(g,"end_m"))||get(g,"begin_m")->valuedouble!=end||get(g,"end_m")->valuedouble<=end)return 0;end=get(g,"end_m")->valuedouble;}
 double previous=-1;for(unsigned i=0;i<count;i++){const cJSON *r=cJSON_GetArrayItem(samples,(int)i);if(!whole(get(r,"sample"),0,1000)||get(r,"sample")->valuedouble<=previous||!whole(get(r,"time_num"),0,1e9)||!whole(get(r,"time_den"),1,1e6)||!vector(get(r,"temperature_k"),cells)||!real(get(r,"source_j"))||!real(get(r,"residual_j")))return 0;previous=get(r,"sample")->valuedouble;
  const cJSON *cases=get(r,"cases");if(!cJSON_IsObject(cases))return 0;const char *names[]={"free","restrained"};for(unsigned k=0;k<2;k++){const cJSON *v=get(cases,names[k]);if(!v)continue;const char *fields[]={"axial_force_n","tension_pa","compression_pa"};for(unsigned f=0;f<3;f++)if(!vector(get(v,fields[f]),cells))return 0;const cJSON *d=get(v,"displacement_m");if(!cJSON_IsArray(d)||cJSON_GetArraySize(d)!=(int)cells)return 0;for(unsigned c=0;c<cells;c++)if(!vector(cJSON_GetArrayItem(d,(int)c),3))return 0;if(!vector(get(v,"left_reaction_n"),3)||!vector(get(v,"right_reaction_n"),3))return 0;}
 }
 return 1;
}
int heated_open(AssemblySession *s,const char *path){
 if(s->human_draft||s->running||!path||!path[0]||strlen(path)>4000)return 0;
 cJSON *candidate=load(path);if(!valid(candidate)){cJSON_Delete(candidate);snprintf(s->diagnostic,sizeof s->diagnostic,"Heated experiment refused: sealed source/mapping/identity validation failed.");return 0;}
 cJSON_Delete(s->heated_document);s->heated_document=candidate;s->heated_sample=(unsigned)cJSON_GetArraySize(get(candidate,"samples"))-1;s->heated_cell=0;s->heated_case=s->heated_provenance=0;s->heated_focus=1;return 1;
}
int heated_select(AssemblySession *s,const cJSON *args){
 if(!s->heated_document||s->human_draft)return 0;unsigned sample=s->heated_sample,cell=s->heated_cell,which=s->heated_case,provenance=s->heated_provenance;
 for(const cJSON *p=args->child;p;p=p->next){for(const cJSON *q=args->child;q!=p;q=q->next)if(!strcmp(q->string,p->string))return 0;
  if(!strcmp(p->string,"case")){if(!text(p,16)||(strcmp(p->valuestring,"free")&&strcmp(p->valuestring,"restrained")))return 0;which=!strcmp(p->valuestring,"restrained");}
  else if(!strcmp(p->string,"sample")){if(!whole(p,0,1000))return 0;const cJSON *rows=get(s->heated_document,"samples");unsigned i;for(i=0;i<(unsigned)cJSON_GetArraySize(rows);i++)if(get(cJSON_GetArrayItem(rows,(int)i),"sample")->valuedouble==p->valuedouble)break;if(i==(unsigned)cJSON_GetArraySize(rows))return 0;sample=i;}
  else if(!strcmp(p->string,"cell")){if(!text(p,63))return 0;const cJSON *rows=get(s->heated_document,"geometry");unsigned i;for(i=0;i<(unsigned)cJSON_GetArraySize(rows);i++)if(!strcmp(get(cJSON_GetArrayItem(rows,(int)i),"cell_id")->valuestring,p->valuestring))break;if(i==(unsigned)cJSON_GetArraySize(rows))return 0;cell=i;}
  else if(!strcmp(p->string,"show_provenance")){if(!cJSON_IsBool(p))return 0;provenance=cJSON_IsTrue(p);}
  else return 0;
 }
 s->heated_sample=sample;s->heated_cell=cell;s->heated_case=which;s->heated_provenance=provenance;s->heated_focus=1;return 1;
}
cJSON *heated_inspect(const AssemblySession *s){
 cJSON *j=cJSON_CreateObject();cJSON_AddBoolToObject(j,"loaded",s->heated_document!=NULL);if(!s->heated_document)return j;
 const char *which=s->heated_case?"restrained":"free";const cJSON *row=cJSON_GetArrayItem(get(s->heated_document,"samples"),(int)s->heated_sample),*g=cJSON_GetArrayItem(get(s->heated_document,"geometry"),(int)s->heated_cell);
 cJSON_AddItemToObject(j,"document",cJSON_Duplicate(s->heated_document,1));cJSON *selection=cJSON_AddObjectToObject(j,"selection");cJSON_AddStringToObject(selection,"case",which);cJSON_AddItemToObject(selection,"sample",cJSON_Duplicate(get(row,"sample"),1));cJSON_AddStringToObject(selection,"cell",get(g,"cell_id")->valuestring);cJSON_AddBoolToObject(selection,"show_provenance",s->heated_provenance);
 cJSON *selected=cJSON_AddObjectToObject(j,"selected");cJSON_AddItemToObject(selected,"geometry",cJSON_Duplicate(g,1));cJSON_AddItemToObject(selected,"time_num",cJSON_Duplicate(get(row,"time_num"),1));cJSON_AddItemToObject(selected,"time_den",cJSON_Duplicate(get(row,"time_den"),1));cJSON_AddItemToObject(selected,"temperature_k",cJSON_Duplicate(cJSON_GetArrayItem(get(row,"temperature_k"),(int)s->heated_cell),1));
 const cJSON *mechanical=get(get(row,"cases"),which);cJSON *fields=cJSON_CreateNull();if(mechanical){cJSON_Delete(fields);fields=cJSON_CreateObject();const char *names[]={"displacement_m","axial_force_n","tension_pa","compression_pa"};for(unsigned i=0;i<4;i++)cJSON_AddItemToObject(fields,names[i],cJSON_Duplicate(cJSON_GetArrayItem(get(mechanical,names[i]),(int)s->heated_cell),1));}
 cJSON_AddItemToObject(selected,"mechanical",fields);return j;
}
