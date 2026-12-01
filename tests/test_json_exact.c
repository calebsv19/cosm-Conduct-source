#include "assembly/assembly.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(void){
 cJSON *root=cJSON_CreateObject(),*row=cJSON_AddArrayToObject(root,"values");
 double values[520]={16.0/42,10.0/42,293.15,1e-6,1e12,-0.0,DBL_MAX,DBL_TRUE_MIN};
 uint64_t state=UINT64_C(0xdba935f5712);
 for(unsigned i=8;i<520;i++){state=state*UINT64_C(6364136223846793005)+1;values[i]=ldexp(1.0+(double)(state>>12)/4503599627370496.0,(int)(i%81)-40);}
 for(unsigned i=0;i<520;i++)cJSON_AddItemToArray(row,cJSON_CreateNumber(values[i]));
 char *text=assembly_print_exact(root);assert(text);cJSON *copy=cJSON_Parse(text);assert(copy);cJSON *other=cJSON_GetObjectItemCaseSensitive(copy,"values");
 for(unsigned i=0;i<520;i++){double actual=cJSON_GetArrayItem(other,(int)i)->valuedouble;assert(!memcmp(&values[i],&actual,sizeof(double)));assert(cJSON_IsNumber(cJSON_GetArrayItem(row,(int)i)));assert(!memcmp(&values[i],&cJSON_GetArrayItem(row,(int)i)->valuedouble,sizeof(double)));}
 cJSON_free(text);cJSON_Delete(copy);cJSON_Delete(root);
 root=cJSON_CreateNumber(INFINITY);assert(!assembly_print_exact(root));cJSON_Delete(root);
 puts("PASS exact JSON:520 bit-exact finite doubles, unchanged source tree and nonfinite refusal");return 0;
}
