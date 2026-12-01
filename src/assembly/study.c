#define _DARWIN_C_SOURCE
#include "assembly.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+1e-9*t.tv_nsec;}
static const cJSON *get(const cJSON *j,const char *k){return cJSON_GetObjectItemCaseSensitive(j,k);}
void study_close(AssemblySession *s){if(s->study_pid>0){kill(-s->study_pid,SIGTERM);waitpid(s->study_pid,NULL,0);}if(s->study_fd>=0&&s->study_buffer)close(s->study_fd);if(s->study_request[0])unlink(s->study_request);s->study_request[0]=0;s->study_pid=0;free(s->study_buffer);s->study_buffer=NULL;}
static void finish(AssemblySession *s,int success){
 cJSON *reply=s->study_bytes?cJSON_ParseWithLengthOpts(s->study_buffer,s->study_bytes+1,NULL,1):NULL;
 const cJSON *state=get(reply,"state"),*error=get(reply,"error");int ok=success&&cJSON_IsTrue(get(reply,"ok"))&&cJSON_IsObject(state);
 if(ok){cJSON_Delete(s->study);s->study=cJSON_Duplicate(state,1);snprintf(s->study_message,sizeof s->study_message,"Accepted %s; existing numerical owners, no feedback.",s->study_operation);}
 else snprintf(s->study_message,sizeof s->study_message,"Refused %s: %.180s",s->study_operation,cJSON_IsString(error)?error->valuestring:"worker interrupted/timeout/response bound; prior accepted state retained");
 s->study_success=ok;s->study_busy=0;s->study_focus=1;s->heated_focus=1;s->revision++;cJSON_Delete(reply);study_close(s);
}
void study_poll(AssemblySession *s){
 if(!s->study_pid)return;int eof=0,ok=1;
 for(;;){ssize_t n=read(s->study_fd,s->study_buffer+s->study_bytes,ASM_REQUEST_BYTES-s->study_bytes);if(n>0){s->study_bytes+=(size_t)n;if(s->study_bytes==ASM_REQUEST_BYTES){ok=0;break;}}else if(n==0){eof=1;break;}else{if(errno!=EAGAIN&&errno!=EINTR)ok=0;break;}}
 int status=0;pid_t done=waitpid(s->study_pid,&status,WNOHANG);
 if(!ok||now()>s->study_deadline){finish(s,0);return;}
 if(done==s->study_pid){close(s->study_fd);s->study_fd=-1;s->study_pid=0;s->study_buffer[s->study_bytes]=0;finish(s,eof&&WIFEXITED(status)&&WEXITSTATUS(status)==0);}
}
cJSON *study_inspect(AssemblySession *s){study_poll(s);cJSON *j=s->study?cJSON_Duplicate(s->study,1):cJSON_CreateObject();cJSON_AddBoolToObject(j,"busy",s->study_busy);cJSON_AddStringToObject(j,"message",s->study_message);return j;}
int study_command(AssemblySession *s,const char *op,const cJSON *args){
 const char *allowed[]={"example","replace","clone","validate","save","open","ledger","run","resume","result","keep","compare","export","replay","cancel","import_esp","import_select","import_accept","import_cancel","import_restore"};int known=0;for(unsigned i=0;i<20;i++)known|=!strcmp(op,allowed[i]);if(!known)return 0;
 if(!strcmp(op,"cancel")){if(!s->study_pid)return 0;study_close(s);s->study_busy=0;snprintf(s->study_message,sizeof s->study_message,"Cancelled worker; inspect the selected output before any new request. Accepted results retained.");return 1;}
 if(s->study_pid||s->human_draft||s->running)return 0;
 cJSON *req=cJSON_CreateObject();cJSON_AddStringToObject(req,"op",op);cJSON_AddItemToObject(req,"args",cJSON_Duplicate(args,1));cJSON_AddItemToObject(req,"state",s->study?cJSON_Duplicate(s->study,1):cJSON_CreateObject());
 cJSON_AddStringToObject(req,"native",THERMAL_STUDY_NATIVE);cJSON_AddStringToObject(req,"structural",THERMAL_STUDY_STRUCTURAL);
 char *bytes=assembly_print_exact(req);cJSON_Delete(req);if(!bytes)return 0;
 const char *temporary=getenv("TMPDIR");if(!temporary||!*temporary)temporary="/private/tmp";
 int path_size=snprintf(s->study_request,sizeof s->study_request,"%s%s%s",temporary,temporary[strlen(temporary)-1]=='/'?"":"/","thermal-study-request-XXXXXX");
 if(path_size<0||(size_t)path_size>=sizeof s->study_request){s->study_request[0]=0;free(bytes);return 0;}
 int input=mkstemp(s->study_request);if(input<0){free(bytes);return 0;}
 size_t count=strlen(bytes);int good=write(input,bytes,count)==(ssize_t)count;free(bytes);close(input);if(!good){unlink(s->study_request);s->study_request[0]=0;return 0;}
 int pipefd[2];if(pipe(pipefd)){unlink(s->study_request);s->study_request[0]=0;return 0;}posix_spawn_file_actions_t actions;posix_spawn_file_actions_init(&actions);posix_spawn_file_actions_adddup2(&actions,pipefd[1],STDOUT_FILENO);posix_spawn_file_actions_addclose(&actions,pipefd[0]);posix_spawn_file_actions_addclose(&actions,pipefd[1]);posix_spawn_file_actions_addopen(&actions,STDIN_FILENO,"/dev/null",O_RDONLY,0);posix_spawn_file_actions_addopen(&actions,STDERR_FILENO,"/dev/null",O_WRONLY,0);
 posix_spawnattr_t attr;posix_spawnattr_init(&attr);posix_spawnattr_setflags(&attr,POSIX_SPAWN_SETPGROUP);posix_spawnattr_setpgroup(&attr,0);
 char *argv[]={THERMAL_HEATED_PYTHON,"-B",THERMAL_STUDY_TOOL,s->study_request,NULL};pid_t pid;int error=posix_spawn(&pid,argv[0],&actions,&attr,argv,environ);posix_spawn_file_actions_destroy(&actions);posix_spawnattr_destroy(&attr);close(pipefd[1]);if(error){close(pipefd[0]);unlink(s->study_request);s->study_request[0]=0;return 0;}
 s->study_pid=pid;s->study_fd=pipefd[0];fcntl(s->study_fd,F_SETFL,O_NONBLOCK);s->study_buffer=calloc(ASM_REQUEST_BYTES+1,1);s->study_bytes=0;s->study_busy=1;s->study_success=0;s->study_deadline=now()+300;snprintf(s->study_operation,sizeof s->study_operation,"%s",op);snprintf(s->study_message,sizeof s->study_message,"Running %s in local worker; accepted results retained.",op);
 if(!s->study_buffer){study_close(s);s->study_busy=0;return 0;}
 if(!strcmp(op,"run")||!strcmp(op,"resume"))return 1;
 s->study_deadline=now()+4;while(s->study_pid){study_poll(s);if(s->study_pid)usleep(1000);}return s->study_success;
}
