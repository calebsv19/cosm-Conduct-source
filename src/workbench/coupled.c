#include "coupled.h"
#include <stdio.h>
#include <stdlib.h>
int thermal_coupled_new(ThermalCoupledWorkbench *s,unsigned scenario,unsigned window){
 if(scenario>2||(window!=5&&window!=10))return 0;
 ThermalCoupledRunner *r=thermal_coupled_create((ThermalCoupledConfig){8,400,window,scenario});
 if(!r){snprintf(s->message,sizeof s->message,"Coupled initialization refused; accepted experiment retained.");return 0;}
 if(s->scenario!=scenario)s->reference.count=0;
 thermal_coupled_destroy(s->runner);s->runner=r;s->trace=*thermal_coupled_trace(r);s->scenario=scenario;s->window=window;s->running=s->replay=0;s->cursor=0;
 snprintf(s->message,sizeof s->message,"Native coupled experiment ready. Step advances one exchange window.");return 1;
}
int thermal_coupled_advance(ThermalCoupledWorkbench *s){
 if(s->replay||!s->runner||thermal_coupled_complete(&s->trace)){s->running=0;return 0;}
 if(!thermal_coupled_step(s->runner)){s->running=0;snprintf(s->message,sizeof s->message,"Window refused: both accepted participants and observations retained.");return 0;}
 s->trace=*thermal_coupled_trace(s->runner);s->cursor=s->trace.count-1;
 if(thermal_coupled_complete(&s->trace)){s->running=0;snprintf(s->message,sizeof s->message,"Complete. Keep reference, then change window to compare; export observations.");}return 1;
}
int thermal_coupled_keep(ThermalCoupledWorkbench *s){if(!thermal_coupled_complete(&s->trace))return 0;s->reference=s->trace;snprintf(s->message,sizeof s->message,"Reference retained. Change window and run the same physical scenario.");return 1;}
int thermal_coupled_load(ThermalCoupledWorkbench *s,const char *path){
 ThermalCoupledTrace *t=calloc(2,sizeof(*t));if(!t)return 0;
 int ok=thermal_coupled_import(path,&t[0],&t[1]);
 if(ok){thermal_coupled_destroy(s->runner);s->runner=NULL;s->trace=t[0];s->reference=t[1];s->scenario=t[0].config.scenario;s->window=t[0].config.window;s->running=0;s->replay=1;s->cursor=0;snprintf(s->message,sizeof s->message,"READ-ONLY REPLAY: observations only, no joint checkpoint or resume.");}free(t);return ok;
}
void thermal_coupled_close(ThermalCoupledWorkbench *s){thermal_coupled_destroy(s->runner);s->runner=NULL;s->running=0;}
