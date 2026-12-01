#include "experiment/durable.h"
#include <stdlib.h>
#include <stdio.h>
int main(int argc,char **argv) {
    if(argc!=4)return 2;
    return thermal_sim_durable_run(argv[1],strtoull(argv[2],NULL,10),atoi(argv[3]),stdout,stderr);
}
