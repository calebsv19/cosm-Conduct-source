#define _DARWIN_C_SOURCE
#include "assembly.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
static int client=-1;static char input[ASM_REQUEST_BYTES+2];static size_t received,sent;static char *output;static time_t started;
static void reset_client(void){if(client>=0)close(client);client=-1;free(output);output=NULL;received=sent=0;}
static int owned_listener=-1;static struct stat owned_socket;static char owned_path[104];
static void unlink_owned(void){struct stat now;if(owned_path[0]&&!lstat(owned_path,&now)&&S_ISSOCK(now.st_mode)&&now.st_uid==getuid()&&now.st_dev==owned_socket.st_dev&&now.st_ino==owned_socket.st_ino)unlink(owned_path);owned_path[0]=0;}
int assembly_socket_open(const char *path){
 if(owned_listener>=0||!path||strlen(path)>=sizeof(((struct sockaddr_un *)0)->sun_path))return -1;
 /* Existing endpoints are never probed, retired or replaced. Explicit owner cleanup only. */
 struct stat st;if(!lstat(path,&st)||errno!=ENOENT)return -1;
 int fd=socket(AF_UNIX,SOCK_STREAM,0);if(fd<0)return -1;struct sockaddr_un addr={0};addr.sun_family=AF_UNIX;strcpy(addr.sun_path,path);
 mode_t old=umask(0077);int bound=bind(fd,(struct sockaddr *)&addr,sizeof addr);umask(old);
 if(bound){close(fd);return -1;}
 if(lstat(path,&owned_socket)){close(fd);return -1;}
 strcpy(owned_path,path);
 if(chmod(path,0600)||listen(fd,4)||fcntl(fd,F_SETFL,O_NONBLOCK)){unlink_owned();close(fd);return -1;}
 owned_listener=fd;return fd;
}
void assembly_socket_poll(int listener,AssemblySession *session){
 if(listener<0)return;
 if(client<0){client=accept(listener,NULL,NULL);if(client<0)return;uid_t uid;gid_t gid;if(getpeereid(client,&uid,&gid)||uid!=getuid()){reset_client();return;}fcntl(client,F_SETFL,O_NONBLOCK);int one=1;setsockopt(client,SOL_SOCKET,SO_NOSIGPIPE,&one,sizeof one);started=time(NULL);}
 if(time(NULL)-started>3){reset_client();return;}
 if(!output){ssize_t n=recv(client,input+received,ASM_REQUEST_BYTES+1-received,0);
  if(n==0){reset_client();return;}if(n<0){if(errno!=EAGAIN&&errno!=EWOULDBLOCK)reset_client();return;}received+=(size_t)n;input[received]=0;
  char *newline=memchr(input,'\n',received);
  if(newline){if((size_t)(newline-input)+1!=received){output=strdup("{\"ok\":false,\"error\":\"one_request_per_connection\"}");}else{*newline=0;output=assembly_control_message(session,input,(size_t)(newline-input));}}
  else if(received>ASM_REQUEST_BYTES){output=strdup("{\"ok\":false,\"error\":\"request_bound\"}");}
  if(!output)return;size_t size=strlen(output);char *line=realloc(output,size+2);if(!line){reset_client();return;}output=line;output[size]='\n';output[size+1]=0;
 }
 size_t size=strlen(output);ssize_t n=send(client,output+sent,size-sent,0);if(n>0)sent+=(size_t)n;else if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK){reset_client();return;}if(sent==size)reset_client();
}
void assembly_socket_close(int listener,const char *path){(void)path;if(listener<0||listener!=owned_listener)return;reset_client();close(listener);owned_listener=-1;unlink_owned();}
