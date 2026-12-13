/* Separate diagnostic build of OpenLeonidaLoader: no game or debugger access. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifndef STATUS_DIR
#define STATUS_DIR "/data/openleonida-status"
#endif
#ifndef BUILD_ID
#error BUILD_ID required
#endif
int main(int argc,char **argv){
 char session[33],prev[33]=""; unsigned char rnd[16]; arc4random_buf(rnd,sizeof rnd);
 for(int i=0;i<16;i++) snprintf(session+2*i,3,"%02x",rnd[i]);
 mkdir(STATUS_DIR,0700);
 for(int i=0;i<600;i++){
  char n[34]={0}; FILE *f=fopen(STATUS_DIR "/request","rb");
  if(f){size_t len=fread(n,1,33,f);fclose(f);
   if(len==32 && strspn(n,"0123456789abcdef")==32 && strcmp(prev,n)){
    char path[256];snprintf(path,sizeof path,STATUS_DIR "/response.%s",session);
    f=fopen(path,"wb");if(!f)return 2;
    int ok=fprintf(f,"{\"protocol\":1,\"component\":\"openleonida-status-only\",\"build\":\"%s\",\"session\":\"%s\",\"nonce\":\"%s\",\"menu_loaded\":false}\n",BUILD_ID,session,n)>0;
    if(fclose(f)||!ok||rename(path,STATUS_DIR "/response"))return 3;
    strcpy(prev,n);
   }
  }
  if(argc==2 && !strcmp(argv[1],"once"))break;
  usleep(100000);
 }
 return 0;
}
