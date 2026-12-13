#include <stdio.h>
#include <string.h>
#include "menu_lifecycle.h"
int ol_rpc_enqueue(const char*,unsigned);int ol_rpc_take(char*,unsigned,int*);
int main(void){char in[4096],out[4096];int n;while(fgets(in,sizeof in,stdin)){if(!ol_rpc_enqueue(in,strlen(in))||ol_rpc_take(out,sizeof out,&n))return 1;ol_menu_tick_completed();if(!ol_rpc_take(out,sizeof out,&n)||n<0)return 2;if(n){puts(out);fflush(stdout);}}return 0;}
