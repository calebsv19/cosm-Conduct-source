#include "assembly.h"
#include <stdio.h>
#include <stdlib.h>
void assembly_scenario_digest(const AssemblyScenario *s,char out[17]){cJSON *j=assembly_json(s);char *text=cJSON_PrintUnformatted(j);uint64_t h=UINT64_C(14695981039346656037);if(text)for(const unsigned char *p=(unsigned char *)text;*p;p++){h^=*p;h*=UINT64_C(1099511628211);}snprintf(out,17,"%016llx",(unsigned long long)h);free(text);cJSON_Delete(j);}
cJSON *assembly_spatial(const AssemblyScenario *s){
 cJSON *j=cJSON_CreateObject();cJSON_AddStringToObject(j,"assembly_id",s->assembly_id);cJSON_AddStringToObject(j,"axis",s->axis);cJSON_AddStringToObject(j,"coordinate_unit","m");cJSON_AddStringToObject(j,"temperature_unit","K");cJSON_AddStringToObject(j,"enthalpy_reference","Each material min_k; structural stress-free temperature is not supplied");cJSON *cells=cJSON_AddArrayToObject(j,"cells");double x=0;
 for(unsigned l=0;l<s->layers;l++){const AssemblyLayer *layer=&s->layer[l];double end=x+layer->thickness_m;for(unsigned n=0;n<layer->cells;n++){cJSON *c=cJSON_CreateObject();char id[72];snprintf(id,sizeof id,"%s:%u",layer->id,n);cJSON_AddStringToObject(c,"cell_id",id);cJSON_AddStringToObject(c,"layer_id",layer->id);cJSON_AddNumberToObject(c,"ordinal",n);cJSON_AddNumberToObject(c,"begin_m",x+layer->thickness_m*n/layer->cells);cJSON_AddNumberToObject(c,"end_m",n+1==layer->cells?end:x+layer->thickness_m*(n+1)/layer->cells);cJSON_AddStringToObject(c,"material_source",layer->source);cJSON_AddNumberToObject(c,"min_k",layer->min_k);cJSON_AddNumberToObject(c,"max_k",layer->max_k);cJSON_AddItemToArray(cells,c);}x=end;}
 return j;
}
