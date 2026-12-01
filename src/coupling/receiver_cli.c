#include "receiver.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int natural(const char *v,uint64_t *out){char *e;errno=0;unsigned long long n=strtoull(v,&e,10);if(!*v||*v=='-'||*e||errno||!n||n>1000000)return 0;*out=n;return 1;}
static int real(const char *v,double *out){char *e;errno=0;double n=strtod(v,&e);if(!*v||*e||errno||!isfinite(n))return 0;*out=n;return 1;}
static void array(const double *v,unsigned n){putchar('[');for(unsigned i=0;i<n;i++)printf("%s%.17g",i?",":"",v[i]);putchar(']');}
int main(int argc,char **argv){
 ThermalReceiverConfig c={0};double width,cv,k,initial,ref,q;uint64_t cells,rate,steps,window;
 if(argc!=11||!natural(argv[1],&cells)||cells>2||!real(argv[2],&width)||!real(argv[3],&cv)||!real(argv[4],&k)||!real(argv[5],&initial)||!real(argv[6],&ref)||
    !natural(argv[7],&rate)||!natural(argv[8],&steps)||!natural(argv[9],&window)||!real(argv[10],&q)||!window||steps/window>4096){
  fputs("usage: solid_receiver_proof CELLS WIDTH_M CV_J_M3_K K_W_M_K INITIAL_K REFERENCE_K RATE TOTAL_STEPS WINDOW_STEPS Q_J_PER_WINDOW\n",stderr);return 2;
 }
 c.version=c.quantity=c.unit=c.sign=1;c.cells=(unsigned)cells;c.area_m2=.0625;c.reference_k=ref;c.max_k=500;
 c.face_lo_m[0]=c.face_lo_m[1]=c.face_lo_m[2]=.375;c.face_hi_m[0]=c.face_hi_m[1]=.625;c.face_hi_m[2]=.375;
 strcpy(c.fixture_sha256,THERMAL_RECEIVER_FIXTURE_ID);strcpy(c.producer_sha256,THERMAL_RECEIVER_PRODUCER_ID);strcpy(c.support_sha256,THERMAL_RECEIVER_SUPPORT_ID);
 c.timebase=(CoreSimTimebase){606,rate};c.total_steps=steps;c.window_steps=window;
 for(unsigned i=0;i<c.cells;i++){c.width_m[i]=width;c.cv_j_m3_k[i]=cv;c.conductivity_w_m_k[i]=k;c.initial_k[i]=initial;}
 ThermalReceiver r;if(!thermal_receiver_init(&c,&r)){fputs("receiver: unsupported configuration\n",stderr);return 2;}
 size_t count=(size_t)(steps/window+1);ThermalReceiverObservation *history=calloc(count,sizeof(*history));if(!history)return 1;
 if(!thermal_receiver_observe(&r,&history[0])){free(history);return 1;}
 for(size_t i=1;i<count;i++){
  CoreSimTimeInterval interval={r.solid.time,{c.timebase,r.solid.time.ticks+window}};ThermalReceiverExchange in;ThermalReceiver next;ThermalReceiverReceipt receipt;
  if(!thermal_receiver_exchange_make(&r,interval,(uint64_t)i,q,&in)||!thermal_receiver_stage(&r,&in,interval.end,&next,&receipt)){
   free(history);fputs("receiver: staged window refused; no complete result\n",stderr);return 1;
  }r=next;history[i]=receipt.accepted_candidate;
 }
 printf("{\"schema\":\"thermal-inert-receiver-observations-v1\",\"source_sha256\":\"%s\",\"fixture_sha256\":\"%s\",\"producer_sha256\":\"%s\",\"support_sha256\":\"%s\",\"binding\":\"%016llx\",\"cells\":%u,\"area_m2\":%.17g,\"reference_k\":%.17g,\"rate\":%llu,\"window_steps\":%llu,\"native_source_j\":%.17g,\"configuration\":{",THERMAL_RECEIVER_SOURCE_ID,c.fixture_sha256,c.producer_sha256,c.support_sha256,(unsigned long long)r.binding,c.cells,c.area_m2,c.reference_k,(unsigned long long)rate,(unsigned long long)window,r.solid.source_j);
 printf("\"width_m\":");array(c.width_m,c.cells);printf(",\"cv_j_m3_k\":");array(c.cv_j_m3_k,c.cells);printf(",\"conductivity_w_m_k\":");array(c.conductivity_w_m_k,c.cells);printf(",\"initial_k\":");array(c.initial_k,c.cells);printf(",\"face_lo_m\":");array(c.face_lo_m,3);printf(",\"face_hi_m\":");array(c.face_hi_m,3);printf(",\"max_k\":%.17g,\"q_j_per_window\":%.17g,\"receiving_cell\":0,\"sign\":\"positive_into_solid\",\"enthalpy_reference_k\":%.17g},\"history\":[",c.max_k,q,c.reference_k);
 for(size_t i=0;i<count;i++){ThermalReceiverObservation *o=&history[i];printf("%s{\"tick\":%llu,\"temperature_k\":",i?",":"",(unsigned long long)o->time.ticks);array(o->temperature_k,c.cells);printf(",\"temperature_rise_k\":");array(o->temperature_rise_k,c.cells);printf(",\"enthalpy_j\":");array(o->enthalpy_j,c.cells);printf(",\"capacity_j_k\":");array(o->capacity_j_k,c.cells);printf(",\"received_q_j\":%.17g,\"solid_change_j\":%.17g,\"balance_residual_j\":%.17g}",o->received_q_j,o->solid_change_j,o->balance_residual_j);}
 printf("]}\n");free(history);return 0;
}
