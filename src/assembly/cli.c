#define _DARWIN_C_SOURCE
#include "assembly.h"
#include "inspection/report_attachment.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>
#include <signal.h>
static volatile sig_atomic_t stopping;
static void stop(int signal){(void)signal;stopping=1;}
int main(int argc,char **argv){
 if(argc==2&&!strcmp(argv[1],"--control-info")){char path[104];if(!assembly_control_endpoint(path,sizeof path))return 1;cJSON *info=cJSON_CreateObject();cJSON_AddStringToObject(info,"profile",assembly_control_profile());cJSON_AddStringToObject(info,"endpoint",path);char *text=cJSON_PrintUnformatted(info);if(!text){cJSON_Delete(info);return 1;}puts(text);free(text);cJSON_Delete(info);return 0;}
 int listen=argc==2&&!strcmp(argv[1],"--listen-default");
 if(argc!=1&&!listen&&(argc!=3||strcmp(argv[1],"--listen")))return 2;
 AssemblySession *s=malloc(sizeof(*s));if(!s)return 1;assembly_init(s);
 if(argc==3||listen){char endpoint[104];const char *path=argc==3?argv[2]:endpoint;if(listen&&!assembly_control_endpoint(endpoint,sizeof endpoint)){free(s);return 1;}int server=assembly_socket_open(path);if(server<0){free(s);return 1;}signal(SIGTERM,stop);signal(SIGINT,stop);fprintf(stderr,"assembly_profile=%s assembly_socket=%s instance=%s\n",assembly_control_profile(),path,s->instance);while(!stopping){study_poll(s);assembly_socket_poll(server,s);if(s->running&&!assembly_advance(s,1))s->running=0;usleep(10000);}assembly_socket_close(server,path);receiver_report_close(s);study_close(s);cJSON_Delete(s->study);cJSON_Delete(s->heated_document);free(s);return 0;}
 char *line=malloc(ASM_REQUEST_BYTES+3);if(!line){free(s);return 1;}
 for(;;){study_poll(s);fd_set set;FD_ZERO(&set);FD_SET(STDIN_FILENO,&set);struct timeval timeout={0,10000};int ready=select(STDIN_FILENO+1,&set,NULL,NULL,&timeout);if(ready<0)break;if(ready){memset(line,0,ASM_REQUEST_BYTES+3);if(!fgets(line,ASM_REQUEST_BYTES+3,stdin))break;char *newline=memchr(line,'\n',ASM_REQUEST_BYTES+2);size_t n=newline?(size_t)(newline-line)+1:0;if(!newline){int ch;while((ch=getchar())!='\n'&&ch!=EOF){}fputs("{\"ok\":false,\"error\":\"request_bound\"}\n",stdout);}else{line[--n]=0;char *reply=assembly_message(s,line,n);if(!reply)break;puts(reply);free(reply);}fflush(stdout);}if(s->running&&!assembly_advance(s,1))s->running=0;}
 free(line);receiver_report_close(s);study_close(s);cJSON_Delete(s->study);cJSON_Delete(s->heated_document);free(s);return 0;
}
