/* Minimal shared-owner reproducer: no gas,receiver adapter or time rebin. */
#include "core_thermal_material_rod.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void){
 CoreThermalMaterialRod m={0};m.count=2;m.area_m2=.0625;
 for(unsigned i=0;i<2;i++){m.width_m[i]=.005;m.material[i]=(CoreThermalMaterial){300,500,160000,160000,.16,.16};}
 double initial[2]={300,300},power[2]={1,0};CoreThermalRodState state;assert(core_thermal_material_rod_init(&m,initial,&state)==CORE_THERMAL_OK);
 for(unsigned i=0;i<3;i++){
  CoreThermalRodState before=state;CoreThermalMaterialRodStep out;memset(&out,0xa5,sizeof out);
  CoreThermalStatus status=core_thermal_material_rod_step(&m,&state,power,1./800,&out);assert(!memcmp(&state,&before,sizeof state));
  assert(status==CORE_THERMAL_OK);state=out.result.state;
  assert(fabs(state.energy_j[0]+state.energy_j[1]-(i+1)/800.)<1e-14);
 }
 printf("{\"status\":\"passed\",\"owner\":\"core_thermal_material_rod_step\",\"core_status\":0,\"meaning\":\"CORE_THERMAL_OK\",\"accepted_microsteps\":3,\"power_w\":[1,0],\"dt_num\":1,\"dt_den\":800,\"capacity_j_k\":[50,50],\"reference_k\":300,\"accepted_energy_j\":[%.17g,%.17g],\"input_unchanged\":true}\n",state.energy_j[0],state.energy_j[1]);
 return 0;
}
