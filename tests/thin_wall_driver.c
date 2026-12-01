#include "core_thermal_material_rod.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
 if(argc!=3)return 2;double dt=strtod(argv[1],NULL);unsigned steps=(unsigned)strtoul(argv[2],NULL,10);
 if(!isfinite(dt)||dt<=0||steps>1000)return 2;
 CoreThermalMaterialRod m={0};m.count=8;m.area_m2=.5;double t[8],p[8]={0};
 for(unsigned i=0;i<8;i++){m.width_m[i]=i<4?.005:.0025;m.material[i]=(CoreThermalMaterial){250,450,100,100,i<4?.4:2,i<4?.4:2};t[i]=300;}
 m.contact[0].resistance_m2_k_per_w=.2;m.contact[4].resistance_m2_k_per_w=.05;m.contact[8].resistance_m2_k_per_w=.1;
 m.end[0]=(CoreThermalEnd){CORE_THERMAL_RESERVOIR,320};m.end[1]=(CoreThermalEnd){CORE_THERMAL_RESERVOIR,280};
 CoreThermalRodState state;if(core_thermal_material_rod_init(&m,t,&state))return 3;
 CoreThermalMaterialRodStep out,before;memset(&out,0x5a,sizeof out);before=out;CoreThermalRodState saved=state;
 for(unsigned mode=0;mode<4;mode++){
  double invalid_dt=mode==0?NAN:mode==1?0:dt;p[0]=mode==2?NAN:mode==3?1e12:0;
  if(!core_thermal_material_rod_step(&m,&state,p,invalid_dt,&out)||memcmp(&out,&before,sizeof out)||memcmp(&state,&saved,sizeof state))return 4;
 }p[0]=0;
 double total_boundary=0,total_initial=0;for(unsigned i=0;i<8;i++)total_initial+=state.energy_j[i];
 for(unsigned n=0;n<steps;n++){
  int status=core_thermal_material_rod_step(&m,&state,p,dt,&out);
  if(status){fprintf(stderr,"refusal dt=%.17g step=%u status=%d\n",dt,n,status);return 5;}
  state=out.result.state;total_boundary+=out.result.boundary_into_j[0]+out.result.boundary_into_j[1];double total=0;
  printf("%u",n+1);for(unsigned i=0;i<8;i++){printf(" %.17g",out.result.temperature_k[i]);total+=state.energy_j[i];}
  printf(" %.17g %.17g\n",out.result.balance_residual_j,total-total_initial-total_boundary);
 }
 return 0;
}
