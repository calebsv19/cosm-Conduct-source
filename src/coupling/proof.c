#include "inert.h"
#include "app/cfd_passive3d.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int init_gas(CfdOpenAtmosphere3d *s,int n,double dt,int diffuse) {
    int dims[3]={n,n,n},lo[3]={3*n/8,3*n/8,3*n/8},hi[3]={5*n/8,5*n/8,5*n/8};
    double length[3]={1,1,1},p[2]={0,0},ambient[2]={300,300};
    if(!cfd_open_atmosphere3d_init(s,dims,length,1,.000018,64,300,diffuse?.25:0,0,dt,p,ambient,p,false,9.81,1./300,.1))return 0;
    s->ground=true;return cfd_open_atmosphere3d_box(s,lo,hi);
}
static int support_cell(const CfdOpenAtmosphere3d *s,int q) {
    int n=s->grid.n[0],i=q%n,j=q/n%n,k=q/(n*n);
    return i>=3*n/8&&i<5*n/8&&j>=3*n/8&&j<5*n/8&&k>=n/8&&k<3*n/8;
}
static int setup_plan(ThermalSimParticipantPlan *p,unsigned rate,int cold) {
    memset(p,0,sizeof(*p));p->version=p->profile=1;p->timebase=(CoreSimTimebase){505,rate};
    p->step_seconds=(CoreSimTimeRatio){1,rate};p->step_ticks=1;p->total_steps=rate;
    p->model.count=2;p->model.area_m2=.0625;
    for(int i=0;i<2;i++){p->model.width_m[i]=.25;p->model.material[i]=(CoreThermalMaterial){300,500,64,64,4,4};}
    p->initial_k[0]=cold?350:300;p->initial_k[1]=cold?330:320;return 1;
}
static int number(const char *s,int *out) {char *end;long n=strtol(s,&end,10);if(!*s||*end||n<1||n>1000)return 0;*out=(int)n;return 1;}
int main(int argc,char **argv) {
    int n,rate,window;
    if(argc!=6||strcmp(argv[1],"inert-robin-v1")||!number(argv[2],&n)||!number(argv[3],&rate)||!number(argv[4],&window)||
       (n!=8&&n!=16)||(rate!=200&&rate!=400&&rate!=800)||window>100||rate%window||
       (strcmp(argv[5],"hot")&&strcmp(argv[5],"cold")&&strcmp(argv[5],"affine")&&strcmp(argv[5],"diffuse")&&strcmp(argv[5],"zero")&&strcmp(argv[5],"refusals"))) {
        fputs("usage: inert_proof inert-robin-v1 8|16 200|400|800 WINDOW_STEPS hot|cold|affine|diffuse|zero|refusals\n",stderr);return 2;
    }
    int cold=!strcmp(argv[5],"cold"),affine=!strcmp(argv[5],"affine"),diffuse=!strcmp(argv[5],"diffuse"),zero=!strcmp(argv[5],"zero");
    CfdMemoryBudget budget={.limit_bytes=64*1024*1024};CfdMemoryBudget *prior=cfd_memory_scope(&budget);
    CfdOpenAtmosphere3d gas={0},work={0};ThermalSimParticipantPlan plan;setup_plan(&plan,(unsigned)rate,cold);
    ThermalSimParticipantState solid;
    if(!init_gas(&gas,n,1./rate,diffuse)||!init_gas(&work,n,1./rate,diffuse)||thermal_sim_participant_init(&plan,&solid))goto failed;
    double capacity=gas.rho*gas.cp*gas.grid.volume;
    for(int q=0;q<gas.grid.count;q++)if(!cfd_open_atmosphere3d_solid(&gas,q)) {
        double rise=cold?0:50;
        if(affine) {double x=((q%n)+.5)/n,y=((q/n%n)+.5)/n;rise=50+20*(x-.5)+10*(y-.5);}
        gas.energy[q]=capacity*rise;
    }
    gas.initial_j=cfd_passive3d_total(gas.energy,gas.grid.count);
    PhysicsSimHeatedFace face={2,-1,plan.initial_k[0],1,zero?0:16,0,0};
    if(!strcmp(argv[5],"refusals")) {
        ThermalSimParticipantState accepted=solid,out;memset(&out,0xa5,sizeof out);ThermalSimParticipantState untouched=out;
        ThermalInertReceipt receipt;memset(&receipt,0xa5,sizeof receipt);ThermalInertReceipt before=receipt;
        double *saved=malloc((size_t)gas.grid.count*sizeof(double));if(!saved)goto failed;
        memcpy(saved,gas.energy,(size_t)gas.grid.count*sizeof(double));CfdOpenAtmosphere3d gas_copy=gas;
        for(int path=0;path<8;path++) {
            ThermalSimParticipantPlan bad=plan;PhysicsSimHeatedFace f=face;uint64_t steps=(uint64_t)window;double depth=.25;
            if(path==0)bad.required_features=1;
            if(path==1)steps=0;
            if(path==2)depth=.2;
            if(path==3)f.h_w_m2_k=NAN;
            if(path==4)bad.model.material[0].cv_max_j_per_m3_k=65;
            if(path==5)bad.model.material[0].max_k=301; /* Candidate enthalpy exceeds range. */
            if(path==6)bad.step_seconds.denominator++;
            if(path==7)work.max_scalar_work_cells=0; /* Failure after solid stages. */
            if(thermal_inert_stage(&bad,&solid,&gas,&work,f,depth,steps,0,&out,&receipt)||
               memcmp(&out,&untouched,sizeof out)||memcmp(&receipt,&before,sizeof receipt)||
               memcmp(&solid,&accepted,sizeof solid)||memcmp(saved,gas.energy,(size_t)gas.grid.count*sizeof(double))||memcmp(&gas,&gas_copy,sizeof gas)) {free(saved);goto failed;}
        }
        work.max_scalar_work_cells=100000000;free(saved);
        puts("{\"refusal_paths\":8,\"accepted_unchanged\":true}");
    } else {
        double q_total=0,max_map=0,max_time=0,max_joint=0;int support_count=0;
        for(int q=0;q<gas.grid.count;q++)support_count+=support_cell(&gas,q);
        printf("{\"profile\":\"inert-robin-v1\",\"grid\":%d,\"rate\":%d,\"window_steps\":%d,\"scenario\":\"%s\",\"support_cells\":%d,\"support_capacity_j_k\":%.17g,\"history\":[",n,rate,window,argv[5],support_count,support_count*capacity);
        for(int tick=0;tick<rate;tick+=window) {
            ThermalSimParticipantState candidate;ThermalInertReceipt receipt;
            if(!thermal_inert_stage(&plan,&solid,&gas,&work,face,.25,(uint64_t)window,q_total,&candidate,&receipt))goto failed;
            /* Joint local adoption: no IO, callbacks, hidden step or fallible action. */
            CfdOpenAtmosphere3d swap=gas;gas=work;work=swap;solid=candidate;q_total+=receipt.q_j;
            max_map=fmax(max_map,fabs(receipt.mapping_residual_j));max_time=fmax(max_time,fabs(receipt.time_residual_j));max_joint=fmax(max_joint,fabs(receipt.joint_residual_j));
            double temperatures[CORE_THERMAL_ROD_MAX_CELLS],rise;
            if(thermal_sim_participant_observe(&plan,&solid,temperatures)||!physics_sim_heated_face_sample(&gas,&face,.25,&rise))goto failed;
            printf("%s[%llu,%.17g,%.17g,%.17g,%.17g]",tick?",":"",(unsigned long long)receipt.end_tick,rise,temperatures[0]-300,temperatures[1]-300,q_total);
        }
        double boundary_in=cfd_passive3d_total(gas.flux,gas.boundary_faces),boundary_out=cfd_passive3d_total(gas.flux+gas.boundary_faces,gas.boundary_faces);
        printf("],\"gas_steps\":%d,\"exact_time\":\"1/1\",\"gas_change_j\":%.17g,\"solid_change_j\":%.17g,\"transfer_j\":%.17g,\"boundary_in_j\":%.17g,\"boundary_out_j\":%.17g,\"max_mapping_residual_j\":%.17g,\"max_time_residual_j\":%.17g,\"max_joint_residual_j\":%.17g",gas.steps,cfd_passive3d_total(gas.energy,gas.grid.count)-gas.initial_j,solid.native.energy_j[0]+solid.native.energy_j[1]-(cold?80:20),q_total,boundary_in,boundary_out,max_map,max_time,max_joint);
    }
    cfd_open_atmosphere3d_destroy(&gas);cfd_open_atmosphere3d_destroy(&work);
    if(budget.live_bytes)goto leak;
    if(strcmp(argv[5],"refusals"))puts(",\"live_bytes\":0}");
    cfd_memory_scope(prior);return 0;
failed:
    fputs("inert proof refused/failed; no joint result accepted\n",stderr);
    cfd_open_atmosphere3d_destroy(&gas);cfd_open_atmosphere3d_destroy(&work);
leak:
    cfd_memory_scope(prior);return 1;
}
