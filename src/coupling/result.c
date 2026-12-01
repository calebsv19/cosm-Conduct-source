#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "runner.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

int thermal_coupled_trace_valid(const ThermalCoupledTrace *t) {
 if(!t||!thermal_coupled_config_valid(t->config)||t->count!=t->config.rate/t->config.window+1||t->count>THERMAL_COUPLED_SAMPLES||strnlen(t->provenance,65)!=64||strspn(t->provenance,"0123456789abcdef")!=64)return 0;
 for(unsigned i=0;i<t->count;i++){
  const ThermalCoupledSample *s=&t->samples[i];
  double v[]={s->temperature_k[0],s->temperature_k[1],s->temperature_k[2],s->q_j,s->gas_change_j,s->solid_change_j,s->power_w,s->mapping_residual_j,s->time_residual_j,s->joint_residual_j};
  for(unsigned j=0;j<10;j++)if(!isfinite(v[j]))return 0;
  if(s->tick!=(uint64_t)i*t->config.window)return 0;
  for(int j=0;j<3;j++)if(s->temperature_k[j]<300||s->temperature_k[j]>500)return 0;
  double tol=8192*DBL_EPSILON*fmax(1,fabs(s->gas_change_j)+fabs(s->solid_change_j)+fabs(s->q_j))*t->config.rate;
  if(fabs(s->gas_change_j+s->q_j)>tol||fabs(s->solid_change_j-s->q_j)>tol||fabs(s->mapping_residual_j)>tol||fabs(s->time_residual_j)>tol||fabs(s->joint_residual_j)>tol)return 0;
  if(i){double expected=(s->q_j-t->samples[i-1].q_j)*t->config.rate/t->config.window;if(fabs(s->power_w-expected)>tol*t->config.rate)return 0;}
  else if(s->q_j||s->gas_change_j||s->solid_change_j||s->power_w)return 0;
 }
 return 1;
}
int thermal_coupled_comparable(const ThermalCoupledTrace *a,const ThermalCoupledTrace *b) {
 return thermal_coupled_trace_valid(a)&&thermal_coupled_trace_valid(b)&&a->config.grid==b->config.grid&&a->config.rate==b->config.rate&&a->config.scenario==b->config.scenario&&!strcmp(a->provenance,b->provenance)&&(a->config.window%b->config.window==0||b->config.window%a->config.window==0);
}
double thermal_coupled_difference(const ThermalCoupledTrace *a,const ThermalCoupledTrace *b) {
 if(!thermal_coupled_comparable(a,b))return NAN;double delta=0;
 for(unsigned i=0;i<a->count;i++)for(unsigned j=0;j<b->count;j++)if(a->samples[i].tick==b->samples[j].tick)for(int k=0;k<3;k++)delta=fmax(delta,fabs(a->samples[i].temperature_k[k]-b->samples[j].temperature_k[k]));
 return delta;
}
static uint64_t checksum(const unsigned char *p,size_t n){uint64_t h=UINT64_C(14695981039346656037);for(size_t i=0;i<n;i++){h^=p[i];h*=UINT64_C(1099511628211);}return h;}
static int write_trace(FILE *f,const ThermalCoupledTrace *t) {
 if(fprintf(f,"trace %u %u %u %u %u %s\n",t->config.grid,t->config.rate,t->config.window,t->config.scenario,t->count,t->provenance)<0)return 0;
 for(unsigned i=0;i<t->count;i++){const ThermalCoupledSample *s=&t->samples[i];if(fprintf(f,"%llu %a %a %a %a %a %a %a %a %a %a\n",(unsigned long long)s->tick,s->temperature_k[0],s->temperature_k[1],s->temperature_k[2],s->q_j,s->gas_change_j,s->solid_change_j,s->power_w,s->mapping_residual_j,s->time_residual_j,s->joint_residual_j)<0)return 0;}return 1;
}
int thermal_coupled_export(const char *path,const ThermalCoupledTrace *t,const ThermalCoupledTrace *reference) {
 if(!path||!thermal_coupled_trace_valid(t)||(reference&&(!thermal_coupled_trace_valid(reference)||!thermal_coupled_comparable(t,reference))))return 0;
 FILE *f=tmpfile();if(!f)return 0;
 int ok=fprintf(f,"thermal-inert-result-v1 observations-only %u\n",reference?2:1)>0&&write_trace(f,t)&&(!reference||write_trace(f,reference));
 long len=ftell(f);if(!ok||len<=0||len>1048500||fflush(f)||fseek(f,0,SEEK_SET)){fclose(f);return 0;}
 unsigned char *bytes=malloc((size_t)len+64);if(!bytes){fclose(f);return 0;}
 ok=fread(bytes,1,(size_t)len,f)==(size_t)len;fclose(f);if(!ok){free(bytes);return 0;}
 int tail=snprintf((char *)bytes+len,64,"checksum %016llx\n",(unsigned long long)checksum(bytes,(size_t)len));size_t size=(size_t)len+(size_t)tail;
 if(mkdir(path,0700)){free(bytes);return 0;}
 int dir=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);int fd=dir<0?-1:openat(dir,"result.txt",O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
 ok=fd>=0;if(ok){size_t sent=0;while(sent<size){ssize_t n=write(fd,bytes+sent,size-sent);if(n<=0){ok=0;break;}sent+=(size_t)n;}if(fsync(fd))ok=0;if(close(fd))ok=0;}
 if(dir>=0){if(ok&&fsync(dir))ok=0;if(!ok)unlinkat(dir,"result.txt",0);close(dir);}if(!ok)rmdir(path);free(bytes);return ok;
}
static int read_trace(FILE *f,ThermalCoupledTrace *t){
 if(fscanf(f,"trace %u %u %u %u %u %64s\n",&t->config.grid,&t->config.rate,&t->config.window,&t->config.scenario,&t->count,t->provenance)!=6||t->count>THERMAL_COUPLED_SAMPLES)return 0;
 for(unsigned i=0;i<t->count;i++){ThermalCoupledSample *s=&t->samples[i];unsigned long long tick;if(fscanf(f,"%llu %la %la %la %la %la %la %la %la %la %la\n",&tick,&s->temperature_k[0],&s->temperature_k[1],&s->temperature_k[2],&s->q_j,&s->gas_change_j,&s->solid_change_j,&s->power_w,&s->mapping_residual_j,&s->time_residual_j,&s->joint_residual_j)!=11)return 0;s->tick=tick;}
 return thermal_coupled_trace_valid(t);
}
int thermal_coupled_import(const char *path,ThermalCoupledTrace *t,ThermalCoupledTrace *reference){
 if(!path||!t||!reference||t==reference)return 0;
 int dir=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);if(dir<0)return 0;int fd=openat(dir,"result.txt",O_RDONLY|O_NOFOLLOW|O_NONBLOCK);close(dir);if(fd<0)return 0;
 struct stat st;if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<60||st.st_size>1048576){close(fd);return 0;}
 size_t size=(size_t)st.st_size;unsigned char *bytes=calloc(size+1,1);if(!bytes){close(fd);return 0;}size_t got=0;while(got<size){ssize_t n=read(fd,bytes+got,size-got);if(n<=0)break;got+=(size_t)n;}close(fd);
 int ok=got==size&&!memchr(bytes,0,size);unsigned long long saved=0;size_t body=size-26;int used=0;
 if(!ok||sscanf((char *)bytes+body,"checksum %16llx\n%n",&saved,&used)!=1||used!=26||checksum(bytes,body)!=saved){free(bytes);return 0;}
 FILE *f=fmemopen(bytes,body,"r");ThermalCoupledTrace *a=calloc(2,sizeof(*a));unsigned count=0;
 ok=f&&a&&fscanf(f,"thermal-inert-result-v1 observations-only %u\n",&count)==1&&(count==1||count==2)&&read_trace(f,&a[0])&&(count==1||read_trace(f,&a[1]))&&fgetc(f)==EOF&&(count==1||thermal_coupled_comparable(&a[0],&a[1]));
 if(ok){*t=a[0];*reference=a[1];}if(f)fclose(f);free(a);free(bytes);return ok;
}
