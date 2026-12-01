#include "assembly.h"
#include "inspection/report_attachment.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
static int keys(const cJSON *j,const char *const *allowed,unsigned n){if(!cJSON_IsObject(j))return 0;for(const cJSON *p=j->child;p;p=p->next){int found=0;for(unsigned i=0;i<n;i++)found|=!strcmp(p->string,allowed[i]);if(!found)return 0;for(const cJSON *q=j->child;q!=p;q=q->next)if(!strcmp(p->string,q->string))return 0;}return 1;}
static cJSON *status(AssemblySession *s,const char *error){cJSON *j=cJSON_CreateObject();cJSON_AddBoolToObject(j,"ok",!error);cJSON_AddNumberToObject(j,"revision",(double)s->revision);cJSON_AddStringToObject(j,"instance",s->instance);if(error){cJSON_AddStringToObject(j,"error",error);if(s->diagnostic[0])cJSON_AddStringToObject(j,"last_native_diagnostic",s->diagnostic);}return j;}
cJSON *assembly_request(AssemblySession *s,const char *op,cJSON *args){cJSON *j=cJSON_CreateObject();cJSON_AddStringToObject(j,"op",op);cJSON_AddNumberToObject(j,"revision",(double)s->revision);cJSON_AddStringToObject(j,"instance",s->instance);cJSON_AddItemToObject(j,"args",args?args:cJSON_CreateObject());return j;}
cJSON *assembly_dispatch(AssemblySession *s,const cJSON *req){
 const char *header[]={"op","revision","instance","args"};if(!keys(req,header,4))return status(s,"invalid_request");
 const cJSON *op=cJSON_GetObjectItemCaseSensitive(req,"op"),*args=cJSON_GetObjectItemCaseSensitive(req,"args");if(!cJSON_IsString(op)||!cJSON_IsObject(args))return status(s,"invalid_request");
 if(!strncmp(op->valuestring,"report_",7))return receiver_report_dispatch(s,req);
 study_poll(s);
 const char *name=op->valuestring;const char *pathkeys[]={"path"},*scenariokeys[]={"scenario"},*indexkeys[]={"index"},*stepkeys[]={"steps"},*samplekeys[]={"sample"};
 if(!strcmp(name,"inspect")){if(!keys(args,samplekeys,1))return status(s,"unknown_argument");const cJSON *p=cJSON_GetObjectItemCaseSensitive(args,"sample");unsigned n=s->trace.count-1;if(p){if(!cJSON_IsNumber(p)||p->valuedouble<0||p->valuedouble>=s->trace.count||floor(p->valuedouble)!=p->valuedouble)return status(s,"invalid_sample");n=(unsigned)p->valuedouble;}cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"state",assembly_inspect(s,n));return j;}
 if(!strcmp(name,"examples")){if(!keys(args,indexkeys,1))return status(s,"unknown_argument");const cJSON *p=cJSON_GetObjectItemCaseSensitive(args,"index");if(!cJSON_IsNumber(p)||p->valuedouble<0||p->valuedouble>5||floor(p->valuedouble)!=p->valuedouble)return status(s,"invalid_example");AssemblyScenario def;assembly_example((unsigned)p->valuedouble,&def);cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"scenario",assembly_json(&def));return j;}
 if(!strcmp(name,"validate")){if(!keys(args,scenariokeys,1))return status(s,"unknown_argument");AssemblyScenario candidate;if(!assembly_parse(cJSON_GetObjectItemCaseSensitive(args,"scenario"),&candidate))return status(s,"invalid_scenario");cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"scenario",assembly_json(&candidate));return j;}
 if(!strcmp(name,"compare")){if(!keys(args,NULL,0))return status(s,"unknown_argument");cJSON *value=assembly_comparison(&s->trace,&s->reference);if(!value)return status(s,"incompatible_or_incomplete_reference");cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"comparison",value);return j;}
 if(!strcmp(name,"heated_inspect")){if(!keys(args,NULL,0))return status(s,"unknown_argument");cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"heated",heated_inspect(s));return j;}
 if(!strcmp(name,"study_inspect")){if(!keys(args,NULL,0))return status(s,"unknown_argument");cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"study",study_inspect(s));return j;}
 const cJSON *revision=cJSON_GetObjectItemCaseSensitive(req,"revision"),*instance=cJSON_GetObjectItemCaseSensitive(req,"instance");if(!cJSON_IsNumber(revision)||revision->valuedouble!=(double)s->revision||!cJSON_IsString(instance)||strcmp(instance->valuestring,s->instance))return status(s,"stale_revision_or_instance");
 if(s->study_busy&&strcmp(name,"study_cancel"))return status(s,"study_worker_busy");
 if(!strncmp(name,"study_",6)){
  if(s->human_draft)return status(s,"human_draft_pending");
  if(!study_command(s,name+6,args)){cJSON *j=status(s,"study_refused_accepted_state_retained");cJSON_AddStringToObject(j,"detail",s->study_message);return j;}
  s->study_focus=s->heated_focus=1;s->revision++;cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"study",study_inspect(s));return j;
 }
 if(!strcmp(name,"heated_open")||!strcmp(name,"heated_select")){
  if(s->human_draft)return status(s,"human_draft_pending");int accepted=0;
  if(s->study_busy&&strcmp(name,"study_cancel"))return status(s,"study_worker_busy");
 if(!strncmp(name,"study_",6)){
  if(s->human_draft)return status(s,"human_draft_pending");
  if(!study_command(s,name+6,args)){cJSON *j=status(s,"study_refused_accepted_state_retained");cJSON_AddStringToObject(j,"detail",s->study_message);return j;}
  s->study_focus=s->heated_focus=1;s->revision++;cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"study",study_inspect(s));return j;
 }
 if(!strcmp(name,"heated_open")){const cJSON *p=cJSON_GetObjectItemCaseSensitive(args,"path");accepted=keys(args,pathkeys,1)&&cJSON_IsString(p)&&heated_open(s,p->valuestring);}
  else accepted=heated_select(s,args);
  if(!accepted)return status(s,"heated_refused_accepted_view_retained");s->study_focus=0;s->revision++;cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"heated",heated_inspect(s));return j;
 }
 int ok=0;
 if(!strcmp(name,"replace")){AssemblyScenario candidate;ok=!s->running&&keys(args,scenariokeys,1)&&assembly_parse(cJSON_GetObjectItemCaseSensitive(args,"scenario"),&candidate)&&assembly_replace(s,&candidate);}
 else if(!strcmp(name,"step")){const cJSON *n=cJSON_GetObjectItemCaseSensitive(args,"steps");ok=!s->running&&keys(args,stepkeys,1)&&cJSON_IsNumber(n)&&n->valuedouble>=1&&n->valuedouble<=64&&floor(n->valuedouble)==n->valuedouble&&assembly_advance(s,(unsigned)n->valuedouble);}
 else if(!strcmp(name,"run")){ok=keys(args,NULL,0)&&!s->replay&&!assembly_complete(&s->trace);if(ok)s->running=1;}
 else if(!strcmp(name,"pause")){ok=keys(args,NULL,0);if(ok)s->running=0;}
 else if(!strcmp(name,"reset")){ok=!s->running&&!s->replay&&keys(args,NULL,0)&&assembly_replace(s,&s->trace.scenario);}
 else if(!strcmp(name,"keep_reference")){ok=keys(args,NULL,0)&&assembly_complete(&s->trace);if(ok)s->reference=s->trace;}
 else if(!strcmp(name,"compare")){if(!keys(args,NULL,0))return status(s,"unknown_argument");cJSON *compare=assembly_comparison(&s->trace,&s->reference);if(!compare)return status(s,"incompatible_or_incomplete_reference");cJSON *j=status(s,NULL);cJSON_AddItemToObject(j,"comparison",compare);return j;}
 else {
  const cJSON *path=cJSON_GetObjectItemCaseSensitive(args,"path");if(!keys(args,pathkeys,1)||!cJSON_IsString(path)||!path->valuestring[0]||strlen(path->valuestring)>4000)return status(s,"invalid_path");
  if(!strcmp(name,"scenario_save")){cJSON *j=assembly_json(&s->trace.scenario);ok=assembly_write_new(path->valuestring,j);cJSON_Delete(j);}
  else if(!strcmp(name,"scenario_open")){cJSON *j=assembly_read(path->valuestring);AssemblyScenario candidate;ok=!s->running&&assembly_parse(j,&candidate)&&assembly_replace(s,&candidate);cJSON_Delete(j);}
  else if(!strcmp(name,"checkpoint_save"))ok=s->running||s->replay ? 0 : assembly_save_checkpoint(s,path->valuestring);
  else if(!strcmp(name,"checkpoint_open"))ok=!s->running&&assembly_open_checkpoint(s,path->valuestring);
  else if(!strcmp(name,"result_export"))ok=assembly_export_result(s,path->valuestring);
  else if(!strcmp(name,"result_replay"))ok=!s->running&&assembly_replay_result(s,path->valuestring);
  else return status(s,"unknown_operation");
  if(ok==ASM_PUBLISHED_UNCONFIRMED){
   cJSON *reply=status(s,"published_confirmation_incomplete");
   cJSON_AddStringToObject(reply,"published_path",path->valuestring);
   return reply;
  }
 }
 if(!ok)return status(s,"refused_accepted_state_retained");s->study_focus=s->heated_focus=0;s->revision++;return status(s,NULL);
}
char *assembly_message(AssemblySession *s,const char *bytes,size_t length){
 cJSON *request=NULL;if(length&&length<=ASM_REQUEST_BYTES&&!memchr(bytes,0,length)&&!strstr(bytes,"\\u0000")){const char *end=NULL;request=cJSON_ParseWithLengthOpts(bytes,length+1,&end,1);}
 cJSON *reply=NULL;
 const cJSON *op=cJSON_GetObjectItemCaseSensitive(request,"op");
 if(s->human_draft&&cJSON_IsString(op)&&strcmp(op->valuestring,"inspect")&&strcmp(op->valuestring,"examples")&&strcmp(op->valuestring,"validate")&&strcmp(op->valuestring,"compare")&&strcmp(op->valuestring,"heated_inspect")&&strcmp(op->valuestring,"study_inspect")&&strncmp(op->valuestring,"report_",7))reply=status(s,"human_draft_pending");
 else reply=request?assembly_dispatch(s,request):status(s,"invalid_json_or_request_bound");char *text=cJSON_IsString(op)&&(!strncmp(op->valuestring,"study_",6)||!strncmp(op->valuestring,"heated_",7)||!strncmp(op->valuestring,"report_",7))?assembly_print_exact(reply):cJSON_PrintUnformatted(reply);cJSON_Delete(reply);cJSON_Delete(request);return text;
}
