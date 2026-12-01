/* Durable JSON keeps each binary64 input intact. Default cJSON's short decimal
 * formatting can move a scenario length before cell bounds are reconstructed.
 * The input tree, scenario digest and normalized checksum rules stay unchanged. */
#include "assembly.h"
#include <float.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
static int exact_numbers(cJSON *node,unsigned depth){
 if(depth>32)return 0;
 for(cJSON *p=node;p;p=p->next){
  if(cJSON_IsNumber(p)){
   if(!isfinite(p->valuedouble))return 0;
   char *text=cJSON_malloc(64);if(!text)return 0;
   int n=snprintf(text,64,"%.*g",DBL_DECIMAL_DIG,p->valuedouble);
   if(n<=0||n>=64){cJSON_free(text);return 0;}
   const struct lconv *locale=localeconv();
   if(locale&&locale->decimal_point&&locale->decimal_point[0]!='.')
    for(char *c=text;*c;c++)if(*c==locale->decimal_point[0])*c='.';
   cJSON_free(p->valuestring);p->valuestring=text;p->type=(p->type&~0xFF)|cJSON_Raw;
  }
  if(p->child&&!exact_numbers(p->child,depth+1))return 0;
 }
 return 1;
}
char *assembly_print_exact(const cJSON *value){
 cJSON *copy=cJSON_Duplicate(value,1);if(!copy)return NULL;
 char *text=exact_numbers(copy,0)?cJSON_PrintUnformatted(copy):NULL;
 cJSON_Delete(copy);return text;
}
