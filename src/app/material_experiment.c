#include "material_experiment.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static int real(const char *text,double *out) {
    if(!*text||strspn(text,"0123456789+-.eE")!=strlen(text))return 0;
    char *end;errno=0;double v=strtod(text,&end);
    if(errno||end==text||*end||!isfinite(v))return 0;
    *out=v;return 1;
}
static int integer(const char *text,unsigned max,unsigned *out) {
    if(!*text||strspn(text,"0123456789")!=strlen(text))return 0;
    char *end;errno=0;unsigned long v=strtoul(text,&end,10);
    if(errno||*end||v<1||v>max)return 0;
    *out=(unsigned)v;return 1;
}
static int line(FILE *file,char *buffer,char **token,unsigned expected) {
    if(!fgets(buffer,512,file)||(!strchr(buffer,'\n')&&!feof(file)))return 0;
    unsigned count=0;
    for(char *p=strtok(buffer," \t\r\n");p;p=strtok(NULL," \t\r\n")) {
        if(count==expected)return 0;
        token[count++]=p;
    }
    return count==expected;
}
int thermal_sim_material_load_stream(FILE *file,ThermalSimMaterialExperiment *out) {
    if(!file||!out)return 2;
    ThermalSimMaterialExperiment e={0};char buffer[512],*token[10];int status=2;
    if(!line(file,buffer,token,9)||strcmp(token[0],"thermal-material-rod-v1")||
       !integer(token[1],CORE_THERMAL_ROD_MAX_CELLS,&e.model.count)||
       !real(token[2],&e.model.area_m2)||!real(token[3],&e.dt_s)||
       !integer(token[4],100000,&e.steps)||e.dt_s<1e-9||e.dt_s>1e9)goto done;
    for(unsigned i=0;i<2;++i) {
        if(!strcmp(token[5+2*i],"insulated"))e.model.end[i].kind=CORE_THERMAL_INSULATED;
        else if(!strcmp(token[5+2*i],"temperature"))e.model.end[i].kind=CORE_THERMAL_RESERVOIR;
        else goto done;
        if(!real(token[6+2*i],&e.model.end[i].temperature_k))goto done;
    }
    for(unsigned i=0;i<e.model.count;++i) {
        CoreThermalMaterial *m=&e.model.material[i];
        if(!line(file,buffer,token,10)||!real(token[0],&e.model.width_m[i])||
           !real(token[1],&m->min_k)||!real(token[2],&m->max_k)||
           !real(token[3],&m->cv_min_j_per_m3_k)||!real(token[4],&m->cv_max_j_per_m3_k)||
           !real(token[5],&m->conductivity_min_w_per_m_k)||!real(token[6],&m->conductivity_max_w_per_m_k)||
           !real(token[7],&e.initial_k[i])||!real(token[8],&e.power_w[i])||
           !real(token[9],&e.model.contact[i].resistance_m2_k_per_w)||fabs(e.power_w[i])>1e12)goto done;
    }
    if(!line(file,buffer,token,2)||strcmp(token[0],"right_contact")||
       !real(token[1],&e.model.contact[e.model.count].resistance_m2_k_per_w))goto done;
    for(int ch;(ch=fgetc(file))!=EOF;)if(!isspace((unsigned char)ch))goto done;
    CoreThermalRodState state;
    if(ferror(file)||core_thermal_material_rod_init(&e.model,e.initial_k,&state)!=CORE_THERMAL_OK)goto done;
    status=0;
 done:
    if(!status)*out=e;
    return status;
}
int thermal_sim_material_load(const char *path,ThermalSimMaterialExperiment *out) {
    FILE *file=fopen(path,"r");if(!file)return 2;
    ThermalSimMaterialExperiment candidate;
    int status=thermal_sim_material_load_stream(file,&candidate);
    if(fclose(file))status=2;
    if(!status)*out=candidate;
    return status;
}
int thermal_sim_material_run(const ThermalSimMaterialExperiment *e,FILE *out,FILE *err) {
    CoreThermalRodState state;
    if(core_thermal_material_rod_init(&e->model,e->initial_k,&state))return 1;
    CoreThermalRodState initial=state;
    double faces[CORE_THERMAL_ROD_MAX_CELLS+1]={0},source=0,sink=0;unsigned max_iterations=0;
    CoreThermalMaterialRodStep last={0};
    for(unsigned step=0;step<e->steps;++step) {
        CoreThermalMaterialRodStep candidate;
        CoreThermalStatus status=core_thermal_material_rod_step(&e->model,&state,e->power_w,e->dt_s,&candidate);
        if(status!=CORE_THERMAL_OK) {
            fprintf(err,"material-rod: rejected step %u (core status %d); accepted_steps=%u; no result published\n",step+1,status,step);return 1;
        }
        last=candidate;state=candidate.result.state;source+=candidate.result.source_j;sink+=candidate.result.sink_j;
        if(candidate.iterations>max_iterations)max_iterations=candidate.iterations;
        for(unsigned i=0;i<=e->model.count;++i)faces[i]+=candidate.result.face_transfer_j[i];
    }
    double initial_total=0,final_total=0,change=0,x=0;
    fprintf(out,"status=ok\nprofile=material-rod-v1\nmethod=enthalpy-backward-euler\ncells=%u\nsteps=%u\ndt_s=%.17g\nelapsed_s=%.17g\nmax_iterations=%u\n",
            e->model.count,e->steps,e->dt_s,e->dt_s*e->steps,max_iterations);
    for(unsigned i=0;i<e->model.count;++i) {
        CoreThermalProperties p;
        if(core_thermal_material_evaluate(&e->model.material[i],last.result.temperature_k[i],&p))return 1;
        initial_total+=initial.energy_j[i];final_total+=state.energy_j[i];change+=state.energy_j[i]-initial.energy_j[i];
        fprintf(out,"cell%u_x_m=%.17g\ncell%u_reference_k=%.17g\ncell%u_initial_k=%.17g\ncell%u_final_k=%.17g\ncell%u_initial_j=%.17g\ncell%u_final_j=%.17g\ncell%u_external_j=%.17g\ncell%u_final_cv_j_per_m3_k=%.17g\ncell%u_final_conductivity_w_per_m_k=%.17g\n",
            i,x+0.5*e->model.width_m[i],i,e->model.material[i].min_k,i,e->initial_k[i],i,last.result.temperature_k[i],
            i,initial.energy_j[i],i,state.energy_j[i],i,e->power_w[i]*e->dt_s*e->steps,
            i,p.capacity_j_per_m3_k,i,p.conductivity_w_per_m_k);x+=e->model.width_m[i];
    }
    for(unsigned i=0;i<=e->model.count;++i)
        fprintf(out,"face%u_transfer_j=%.17g\nface%u_contact_m2_k_per_w=%.17g\n",i,faces[i],i,e->model.contact[i].resistance_m2_k_per_w);
    fprintf(out,"initial_total_j=%.17g\nfinal_total_j=%.17g\nsource_j=%.17g\nsink_j=%.17g\nleft_boundary_into_j=%.17g\nright_boundary_into_j=%.17g\nstored_change_j=%.17g\nbalance_residual_j=%.17g\n",
        initial_total,final_total,source,sink,faces[0],-faces[e->model.count],change,
        change-source+sink-faces[0]+faces[e->model.count]);return ferror(out)?1:0;
}
