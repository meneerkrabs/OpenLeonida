/* Host-only stubs for the menu actions ol_mcp_dispatch calls; the real ones live with the menu. */
#include "spooner_spawn.h"
#include "natives.h"
#include <stdint.h>
#include <string.h>
float ol_host_tp[3]; int ol_host_tp_calls;
int ol_action_teleport(float x, float y, float z){ ol_host_tp[0]=x; ol_host_tp[1]=y; ol_host_tp[2]=z; ++ol_host_tp_calls; return 1; }
uint64_t ol_host_native_handler; uint64_t ol_host_native_args[OL_NATIVE_MAX_SLOTS]; int ol_host_native_slots; int ol_host_native_calls;
int ol_action_native(uintptr_t handler, const uint64_t *args, int slots, uint64_t out[4]){
	ol_host_native_handler=handler; ol_host_native_slots=slots; ++ol_host_native_calls;
	for(int i=0;i<slots;i++) ol_host_native_args[i]=args[i];
	for(int i=0;i<4;i++) out[i]=0x1111111111111111ull*(uint64_t)(i+1);
	return 1;
}
uint8_t ol_scratch[0x400];
int ol_host_scratch_writes, ol_host_scratch_reads;
int ol_action_scratch_write(uint32_t off, const uint8_t *p, uint32_t n){ if(off>0x400||n>0x400-off) return 0; memcpy(ol_scratch+off,p,n); ++ol_host_scratch_writes; return 1; }
int ol_action_scratch_read(uint32_t off, uint8_t *p, uint32_t n){ if(off>0x400||n>0x400-off) return 0; memcpy(p,ol_scratch+off,n); ++ol_host_scratch_reads; return 1; }
uint64_t ol_host_call_fn_addr; uint64_t ol_host_call_fn_args[6]; int ol_host_call_fn_n;
uint64_t ol_action_call_fn(uintptr_t fn, const uint64_t *a, int n){ ol_host_call_fn_addr=fn; ol_host_call_fn_n=n; for(int i=0;i<n;i++) ol_host_call_fn_args[i]=a[i]; return 0xdeadbeefcafe1234ull; }
/* menu globals that savedloc.c reads when it refreshes its status row */
int32_t g_page;
int32_t g_showFooter = 1;
int32_t g_rev;

/* Spooner object creator stand-in: the real module lives in spooner_spawn.c and is not linked into these harnesses. */
uint64_t ol_host_spooner_model; int ol_host_spooner_requests, ol_host_spooner_accept = 1, ol_host_spooner_state, ol_host_spooner_status;
uint64_t ol_host_spooner_handle[2];
int spooner_spawn_request(uint64_t model_hash){ ++ol_host_spooner_requests; ol_host_spooner_model=model_hash; return ol_host_spooner_accept; }
int spooner_spawn_state(void){ return ol_host_spooner_state; }
int spooner_spawn_last_status(void){ return ol_host_spooner_status; }
void spooner_spawn_handle(uint64_t out[2]){ if(out){ out[0]=ol_host_spooner_handle[0]; out[1]=ol_host_spooner_handle[1]; } }

/* viceonline_menu.c is not in this harness: record what vo_session files for the script tick. */
static void copy_plain(char *d, unsigned n, const char *s)
{
    unsigned i;
    for (i = 0; i + 1 < n && s && s[i]; ++i) d[i] = s[i];
    d[i] = 0;
}

int ol_host_vo_req_kind, ol_host_vo_req_id, ol_host_vo_req_n, ol_host_vo_result, ol_host_vo_busy;
char ol_host_vo_req_a[24], ol_host_vo_req_b[96];
int viceonline_mcp_request(uint32_t kind, uint32_t id, const char *a, const char *b)
{
    if (ol_host_vo_busy) return 0;
    ol_host_vo_req_kind = (int)kind; ol_host_vo_req_id = (int)id; ++ol_host_vo_req_n;
    copy_plain(ol_host_vo_req_a, sizeof ol_host_vo_req_a, a);
    copy_plain(ol_host_vo_req_b, sizeof ol_host_vo_req_b, b);
    return 1;
}
int viceonline_mcp_result(void) { return ol_host_vo_result; }

/* walk_task.c is not in this harness: the teleport tool's walk option only needs the entry point. */
int ol_action_walk(float x, float y, float z, float speed) { (void)x; (void)y; (void)z; (void)speed; return 1; }
