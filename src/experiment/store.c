#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#include "store.h"
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int thermal_sim_store_read(int dirfd,const char *name,char **out,size_t *length) {
    int fd=openat(dirfd,name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);if(fd<0)return 1;
    struct stat st;if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>THERMAL_SIM_STORE_MAX_BYTES){close(fd);return 1;}
    size_t n=(size_t)st.st_size;char *bytes=malloc(n+1);if(!bytes){close(fd);return 1;}
    size_t used=0;while(used<n){ssize_t got=read(fd,bytes+used,n-used);if(got<=0){free(bytes);close(fd);return 1;}used+=(size_t)got;}
    char extra;int bad=read(fd,&extra,1)!=0;if(close(fd))bad=1;
    if(bad){free(bytes);return 1;}bytes[n]=0;*out=bytes;*length=n;return 0;
}
int thermal_sim_store_publish(int dirfd,const char *bytes,size_t n,uint64_t expected,int fresh,int fault) {
    if(!fresh) {
        char *old;size_t length;if(thermal_sim_store_read(dirfd,"checkpoint.txt",&old,&length))return 1;
        uint64_t hash=thermal_sim_hash_bytes(old,length);free(old);if(hash!=expected)return 1;
    }
    static unsigned serial;char name[128];
    snprintf(name,sizeof(name),".checkpoint.%ld.%u.tmp",(long)getpid(),serial++);
    int fd=openat(dirfd,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);if(fd<0)return 1;
    size_t written=0;int bad=0;
    while(written<n){ssize_t result=write(fd,bytes+written,n-written);if(result<=0){bad=1;break;}written+=(size_t)result;}
    if(fsync(fd))bad=1;
    if(close(fd))bad=1;
    if(bad){unlinkat(dirfd,name,0);return 1;}
    if(fault==1)_exit(75);
    if(fresh) {
        if(linkat(dirfd,name,dirfd,"checkpoint.txt",0)){unlinkat(dirfd,name,0);return 1;}
        if(unlinkat(dirfd,name,0))return 2;
    } else if(renameat(dirfd,name,dirfd,"checkpoint.txt")){unlinkat(dirfd,name,0);return 1;}
    if(fsync(dirfd))return 2;
    if(fault==2)_exit(75);
    return 0;
}
