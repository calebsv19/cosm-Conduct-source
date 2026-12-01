#include "workbench/session.h"
#include "app/material_experiment.h"
#include "experiment/durable.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv) {
    assert(argc==2);unsigned checks=0;
    for(int preset=0;preset<3;preset++) {
        ThermalWorkbench ui={0};assert(!thermal_workbench_preset(&ui,preset));
        CoreThermalRodState oracle;assert(!core_thermal_material_rod_init(&ui.plan.model,ui.plan.initial_k,&oracle));
        double source=0,sink=0,faces[257]={0};
        for(int step=0;step<600;step++) {
            CoreThermalMaterialRodStep direct;assert(!core_thermal_material_rod_step(&ui.plan.model,&oracle,ui.plan.power_w,1,&direct));
            assert(!thermal_workbench_step(&ui));oracle=direct.result.state;
            assert(!memcmp(&oracle,&ui.state.native,sizeof oracle));source+=direct.result.source_j;sink+=direct.result.sink_j;
            for(unsigned i=0;i<=ui.plan.model.count;i++){faces[i]+=direct.result.face_transfer_j[i];assert(faces[i]==ui.state.faces_j[i]);}
            assert(source==ui.state.source_j&&sink==ui.state.sink_j);checks++;
        }
        assert(fabs(thermal_workbench_balance(&ui))<1e-8);
        if(!preset){double t[256];thermal_sim_participant_observe(&ui.plan,&ui.state,t);assert(fabs(t[0]-360)<1e-9);}
        ThermalSimParticipantState accepted=ui.state;strcpy(ui.draft[0],"NaN");assert(thermal_workbench_apply(&ui));assert(!memcmp(&accepted,&ui.state,sizeof accepted));checks++;
        char path[4096];snprintf(path,sizeof path,"%s/preset%d",argv[1],preset);assert(!thermal_workbench_save(&ui,path));
        ThermalWorkbench restored={0};assert(!thermal_workbench_open(&restored,path));assert(!memcmp(&ui.state,&restored.state,sizeof ui.state));assert(restored.history_count==1);checks++;
        assert(thermal_workbench_save(&ui,path));assert(!memcmp(&ui.state,&accepted,sizeof accepted));checks++;
        assert(thermal_workbench_open(&ui,"/nonexistent/thermal-ts6"));assert(!memcmp(&ui.state,&accepted,sizeof accepted));checks++;
        uint64_t old_domain=ui.plan.timebase.domain;assert(!thermal_workbench_reset(&ui)&&ui.state.completed_steps==0);assert(ui.plan.timebase.domain!=old_domain);assert(!ui.running);checks++;
    }
    ThermalWorkbench s={0};thermal_workbench_preset(&s,0);strcpy(s.draft[0],"449.99");strcpy(s.draft[1],"100");assert(!thermal_workbench_apply(&s));
    ThermalSimParticipantState old=s.state;assert(thermal_workbench_step(&s));assert(!memcmp(&old,&s.state,sizeof old));checks++;
    printf("PASS session: %u parity, analytic, draft/native refusal, save/reopen and reset checks\n",checks);
}
