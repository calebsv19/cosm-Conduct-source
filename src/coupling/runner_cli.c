#include "runner.h"
#include "app/cfd_memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *names[]={"hot","cold","zero","affine","diffuse"};
static int number(const char *s,unsigned *out){char *end;unsigned long v=strtoul(s,&end,10);if(!*s||*end||v>1000)return 0;*out=(unsigned)v;return 1;}
static void print_trace(const ThermalCoupledTrace *t){
 const ThermalCoupledSample *last=&t->samples[t->count-1];
 printf("{\"profile\":\"inert-robin-v1\",\"grid\":%u,\"rate\":%u,\"window_steps\":%u,\"scenario\":\"%s\",\"provenance\":\"%s\",\"history\":[",t->config.grid,t->config.rate,t->config.window,names[t->config.scenario],t->provenance);
 for(unsigned i=1;i<t->count;i++){const ThermalCoupledSample *s=&t->samples[i];printf("%s[%llu,%.17g,%.17g,%.17g,%.17g]",i==1?"":",",(unsigned long long)s->tick,s->temperature_k[0]-300,s->temperature_k[1]-300,s->temperature_k[2]-300,s->q_j);}
 printf("],\"gas_change_j\":%.17g,\"solid_change_j\":%.17g,\"transfer_j\":%.17g,\"live_bytes\":0}\n",last->gas_change_j,last->solid_change_j,last->q_j);
}
int main(int argc,char **argv){
 if(argc==3&&!strcmp(argv[1],"--replay")){ThermalCoupledTrace *t=calloc(2,sizeof(*t));if(!t)return 1;int ok=thermal_coupled_import(argv[2],&t[0],&t[1]);if(ok)print_trace(t);free(t);return ok?0:2;}
 ThermalCoupledConfig c={0};if((argc!=6&&argc!=8)||strcmp(argv[1],"inert-robin-v1")||!number(argv[2],&c.grid)||!number(argv[3],&c.rate)||!number(argv[4],&c.window)||(argc==8&&strcmp(argv[6],"--export")))return 2;
 for(c.scenario=0;c.scenario<5;c.scenario++)if(!strcmp(argv[5],names[c.scenario]))break;
 if(!thermal_coupled_config_valid(c))return 2;
 CfdMemoryBudget budget={.limit_bytes=64*1024*1024};CfdMemoryBudget *prior=cfd_memory_scope(&budget);
 ThermalCoupledRunner *r=thermal_coupled_create(c);int ok=r!=NULL;
 while(ok&&!thermal_coupled_complete(thermal_coupled_trace(r)))ok=thermal_coupled_step(r);
 if(ok&&argc==8)ok=thermal_coupled_export(argv[7],thermal_coupled_trace(r),NULL);
 if(ok)print_trace(thermal_coupled_trace(r));thermal_coupled_destroy(r);cfd_memory_scope(prior);if(budget.live_bytes)return 1;return ok?0:1;
}
