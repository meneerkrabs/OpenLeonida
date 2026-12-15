#include "menu_lifecycle.h"
/* Publishes the count of completed ticks to the resident loader's watchdog (globals.c overrides this; host harnesses without a control
 * block keep the empty default, the same weak-default pattern as mcp_protocol.c). */
__attribute__((weak)) void ol_tick_publish(unsigned completed){(void)completed;}
static unsigned ready,ticks;
unsigned ol_menu_tick_count(void){return __atomic_load_n(&ticks,__ATOMIC_RELAXED);}
#ifdef OL_TICK_RPC
void ol_rpc_tick(void);
#endif
enum { EMPTY, WRITING, PENDING, HANDLING, DONE, READING };
static unsigned state;
static char request[33], response[33];
static int claim(unsigned from,unsigned to){return __atomic_compare_exchange_n(&state,&from,to,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);}
int ol_status_submit(const char *n,unsigned len){
 if(!n || len!=32)return 0;
 for(unsigned i=0;i<32;i++)if(!(n[i]>='0'&&n[i]<='9')&&!(n[i]>='a'&&n[i]<='f'))return 0;
 if(!claim(EMPTY,WRITING))return 0;
 for(unsigned i=0;i<32;i++)request[i]=n[i];
 __atomic_store_n(&state,PENDING,__ATOMIC_RELEASE);return 1;
}
int ol_status_take(char out[33]){
 if(!out || !claim(DONE,READING))return 0;
 for(unsigned i=0;i<33;i++)out[i]=response[i];
 __atomic_store_n(&state,EMPTY,__ATOMIC_RELEASE);return 1;
}
int ol_menu_status_reply(const char *challenge, unsigned length, char out[33]){
 if (!challenge || !out || length != 32 || !ol_menu_ready()) return 0;
 for (unsigned i=0;i<32;i++) {char c=challenge[i];if (!(c>='0' && c<='9') && !(c>='a' && c<='f')) return 0;}
 for (unsigned i=0;i<32;i++) out[i]=challenge[i];
 out[32]=0;return 1;
}
#ifdef OL_FILE_STATUS
void ol_menu_poll_status(void);
#endif
void ol_menu_tick_completed(void){
 unsigned done=__atomic_add_fetch(&ticks,1u,__ATOMIC_RELAXED);
 /* The resident loader's tick watchdog reads the number of completed ticks from the control block. */
 ol_tick_publish(done);
 __atomic_store_n(&ready,1u,__ATOMIC_RELEASE);
#ifdef OL_TICK_RPC
 ol_rpc_tick();
#endif
 if(claim(PENDING,HANDLING)){
  int valid=ol_menu_status_reply(request,32,response);
  __atomic_store_n(&state,valid?DONE:EMPTY,__ATOMIC_RELEASE);
 }
#ifdef OL_FILE_STATUS
 ol_menu_poll_status();
#endif
}
int ol_menu_ready(void){ return __atomic_load_n(&ready,__ATOMIC_ACQUIRE)!=0; }
