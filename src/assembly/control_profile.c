#define _DARWIN_C_SOURCE
#include "assembly.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef THERMAL_CONTROL_DEFAULT_PROFILE
#define THERMAL_CONTROL_DEFAULT_PROFILE "source"
#endif
const char *assembly_control_profile(void){return THERMAL_CONTROL_DEFAULT_PROFILE;}
int assembly_control_endpoint(char *path,size_t size){
 const char *root=getenv("THERMAL_CONTROL_RUNTIME_ROOT");
 if(root){struct stat st;if(root[0]!='/'||lstat(root,&st)||!S_ISDIR(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&0077))return 0;}
 else root="/private/tmp";
 int n=snprintf(path,size,"%s/thermal-sim-%s-%u.sock",root,assembly_control_profile(),(unsigned)getuid());
 return n>0&&(size_t)n<size&&n<104;
}
/* The socket envelope is app control policy, separate from the model dispatcher. */
char *assembly_control_message(AssemblySession *session,const char *input,size_t length){
 const char *end=NULL;cJSON *request=length&&length<=ASM_REQUEST_BYTES&&!memchr(input,0,length)&&!strstr(input,"\\u0000")?cJSON_ParseWithLengthOpts(input,length+1,&end,1):NULL;
 const cJSON *profile=cJSON_GetObjectItemCaseSensitive(request,"control_profile");
 unsigned profiles=0;for(const cJSON *field=request?request->child:NULL;field;field=field->next)if(field->string&&!strcmp(field->string,"control_profile"))profiles++;
 int matches=profiles==1&&cJSON_IsString(profile)&&!strcmp(profile->valuestring,assembly_control_profile());
 cJSON *reply=NULL;
 if(matches){cJSON_DeleteItemFromObjectCaseSensitive(request,"control_profile");char *body=assembly_print_exact(request);char *text=body?assembly_message(session,body,strlen(body)):NULL;free(body);reply=text?cJSON_Parse(text):NULL;free(text);}
 else {reply=cJSON_CreateObject();cJSON_AddBoolToObject(reply,"ok",0);cJSON_AddStringToObject(reply,"error","control_profile_mismatch");cJSON_AddStringToObject(reply,"instance",session->instance);cJSON_AddNumberToObject(reply,"revision",(double)session->revision);}
 cJSON_Delete(request);if(!reply)return NULL;cJSON_AddStringToObject(reply,"control_profile",assembly_control_profile());char *text=assembly_print_exact(reply);cJSON_Delete(reply);return text;
}
