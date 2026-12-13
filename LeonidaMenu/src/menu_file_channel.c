/* Optional status-only mailbox for hosts providing ordinary file I/O. */
#ifdef OL_FILE_STATUS
#include <stdio.h>
#include <string.h>
#include "menu_lifecycle.h"
#ifndef OL_STATUS_DIR
#define OL_STATUS_DIR "/data/openleonida-menu-status"
#endif
void ol_menu_poll_status(void){
 static unsigned skip; static char previous[33]; char in[33],answer[33];
 if(skip){--skip;return;} skip=14;
 FILE *f=fopen(OL_STATUS_DIR "/request","rb");if(!f)return;
 size_t n=fread(in,1,sizeof in,f);int bad=ferror(f);fclose(f);
 if(bad || n!=32 || !memcmp(in,previous,32) || !ol_menu_status_reply(in,(unsigned)n,answer))return;
 f=fopen(OL_STATUS_DIR "/response.tmp","wb");if(!f)return;
 int ok=fprintf(f,"{\"protocol\":1,\"component\":\"openleonida-menu\",\"menu_ready\":true,\"nonce\":\"%s\"}\n",answer)>0;
 if(fclose(f)==0 && ok && rename(OL_STATUS_DIR "/response.tmp",OL_STATUS_DIR "/response")==0)memcpy(previous,answer,33);
}
#endif
