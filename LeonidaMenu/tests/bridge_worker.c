#include <stdio.h>
#include <string.h>
#include "menu_lifecycle.h"
#include "rpc_box.h"
#include "bridge.h"
static int gone;
static bool rd(void*c,uint64_t off,void*b,uint32_t n){(void)c;if(gone||off+n>sizeof ol_rpc_box)return false;memcpy(b,(char*)&ol_rpc_box+off,n);return true;}
static bool wr(void*c,uint64_t off,const void*b,uint32_t n){(void)c;if(gone||off+n>sizeof ol_rpc_box)return false;memcpy((char*)&ol_rpc_box+off,b,n);return true;}
int main(int argc,char**argv){if(argc<2)return 9;struct ol_bridge br={rd,wr,0,argv[1]};char in[32];
 while(fgets(in,sizeof in,stdin)){int r=0;if(!strcmp(in,"step\n"))r=ol_bridge_step(&br);else if(!strcmp(in,"tick\n"))ol_menu_tick_completed();else if(!strcmp(in,"gone\n"))gone=1;else if(!strcmp(in,"back\n"))gone=0;else if(!strcmp(in,"badmagic\n"))ol_rpc_box.magic=1;printf("%d\n",r);fflush(stdout);}return 0;}
