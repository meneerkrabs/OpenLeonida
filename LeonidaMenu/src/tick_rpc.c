/* One bounded RPC per tick, with one outstanding reply. For a text frame the menu only ever moves PENDING -> HANDLING -> DONE.
 * A file-service frame (fs_client.h) goes the other way round: the menu posts FS_REQ into fs_req (PENDING), the resident loader
 * (LeonidaLoader/source/bridge.c) serves it and moves the box to DONE with FS_RESP in fs_resp, and the next tick delivers it. */
#include "rpc_box.h"
#include "fs_frame.h"
#include "fs_client.h"
int ol_mcp_dispatch(const char *,char *,unsigned);
struct ol_rpc_box ol_rpc_box={.magic=OL_RPC_MAGIC};
#define B ol_rpc_box
static int claim(unsigned from,unsigned to){return __atomic_compare_exchange_n(&B.state,&from,to,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);}
int ol_rpc_enqueue(const char *p,unsigned n){if(!p||!n||n>=sizeof B.input)return 0;for(unsigned i=0;i<n;i++)if(!p[i])return 0;if(!claim(OL_RPC_EMPTY,OL_RPC_WRITING))return 0;for(unsigned i=0;i<n;i++)B.input[i]=p[i];B.input[n]=0;__atomic_store_n(&B.state,OL_RPC_PENDING,__ATOMIC_RELEASE);return 1;}
int ol_rpc_take(char *p,unsigned cap,int *n){if(!p||cap<sizeof B.output||!n||!claim(OL_RPC_DONE,OL_RPC_READING))return 0;*n=B.length;if(B.length>0)for(int i=0;i<=B.length;i++)p[i]=B.output[i];__atomic_store_n(&B.state,OL_RPC_EMPTY,__ATOMIC_RELEASE);return 1;}

/* ---- file service: the one outstanding request of fs_client.c ------------------------------------------------------------- */
static OlFsDone fs_done;   /* set while the request is posted, cleared before its callback runs (the callback may post again) */
static void *fs_user;
static int fs_is_write;    /* a write reply has no payload: len counts the bytes written */
static void fs_finish(const OlFsResult *r){OlFsDone d=fs_done;void *u=fs_user;fs_done=0;if(d)d(r,u);}
static int eq(const char *s,unsigned n,const char *l){unsigned i=0;while(i<n&&l[i]&&s[i]==l[i])++i;return i==n&&!l[i];}
/* The loader's reason as one of the static strings fs_client.h names; 0 when it is not one of them. */
static const char *fs_error(const char *s,unsigned n)
{
	static const char *const known[]={"busy","frame","path","open","offset","write","seek"};
	for(unsigned i=0;i<sizeof known/sizeof *known;i++)if(eq(s,n,known[i]))return known[i];
	return 0;
}
char ol_fs_diag[64]="";
/* Diagnostic text for a refused reply frame (shown in the Settings status row on the console): lengths as the menu saw them. */
static void diag(unsigned len,unsigned fsl,unsigned hl)
{
	unsigned v[3]={len,fsl,hl};unsigned o=0;
	for(unsigned k=0;k<3;k++){const char *pre=k==0?"frame len=":(k==1?" fsl=":" hl=");for(const char *q=pre;*q&&o<60;q++)ol_fs_diag[o++]=*q;char d[12];unsigned m=0;do{d[m++]=(char)('0'+v[k]%10);v[k]/=10;}while(v[k]);while(m&&o<60)ol_fs_diag[o++]=d[--m];}
	ol_fs_diag[o]=0;
}
static void fs_fail(OlFsResult *r,const char *why){const OlFsResult f={0,why,0,0,0};*r=f;}
/* Parses the reply in fs_resp: 4-byte header length | flat JSON header | payload (the bytes of a read).
 * bridge.c writes the frame's length into the box's length field; fs_len is only trusted as a fallback.
 * "ok" is read with ol_ff_find rather than ol_ff_get_bool: the latter's memcmp becomes a libc call under LTO. */
static void fs_parse(OlFsResult *r)
{
	const unsigned char *f=(const unsigned char *)B.fs_resp;
	unsigned len=(B.length>0&&(uint32_t)B.length<=sizeof B.fs_resp)?(unsigned)B.length:B.fs_len;
	unsigned hl=len>=4?ol_ff_hdr_len(f):0;
	char h[256];
	long n=0,t=0;
	fs_fail(r,"frame");
	if(len>sizeof B.fs_resp||!hl||hl>len-4||hl>=sizeof h){diag(len,B.fs_len,hl);r->error=ol_fs_diag;return;}
	for(unsigned i=0;i<hl;i++)h[i]=(char)f[4+i];
	h[hl]=0;
	const char *e=0;unsigned en=0;
	if(!(e=ol_ff_find(h,hl,"ok",&en))||(!eq(e,en,"true")&&!eq(e,en,"false")))return;
	if(!eq(e,en,"true")){r->error=ol_ff_get_str(h,"error",&e,&en)?fs_error(e,en):0;return;}
	if(!ol_ff_get_int(h,"len",&n)||!ol_ff_get_int(h,"total",&t)||n<0||t<0)return;
	if(!fs_is_write&&(4+(unsigned long)hl+(unsigned long)n>len)){diag(len,B.fs_len,hl);r->error=ol_fs_diag;return;}
	r->ok=1;r->error=0;r->len=(unsigned)n;r->total=(unsigned)t;
	r->data=(!fs_is_write&&n)?f+4+hl:0;
}
/* Delivers a finished reply, if one is waiting: DONE -> READING -> callback -> EMPTY, with the box back to text frames.
 * 1 when the outstanding request was completed, 0 when there was nothing to deliver. */
int ol_rpc_fs_deliver(void)
{
	if(__atomic_load_n(&B.kind,__ATOMIC_ACQUIRE)!=OL_RPC_FS_RESP)return 0;
	if(!claim(OL_RPC_DONE,OL_RPC_READING)){
		/* Not DONE: the loader drops a DONE box it finds before the menu ticked (bridge.c). The reply is gone: fail the
		 * request instead of staying busy forever. Any other state is somebody else's turn. */
		if(__atomic_load_n(&B.state,__ATOMIC_ACQUIRE)!=OL_RPC_EMPTY)return 0;
		uint32_t kind=OL_RPC_MCP;__atomic_store_n(&B.kind,kind,__ATOMIC_RELEASE);
		if(fs_done){OlFsResult r;fs_fail(&r,"frame-drop1");fs_finish(&r);}
		return 1;
	}
	OlFsResult r;
	fs_parse(&r);
	uint32_t kind=OL_RPC_MCP;__atomic_store_n(&B.kind,kind,__ATOMIC_RELEASE);
	__atomic_store_n(&B.state,OL_RPC_EMPTY,__ATOMIC_RELEASE);
	fs_finish(&r);
	return 1;
}
int ol_rpc_fs_busy(void){return __atomic_load_n(&fs_done,__ATOMIC_ACQUIRE)!=0;}
/* Publishes a frame built in fs_req (len bytes) and remembers who to tell. 0 when the box is not EMPTY. */
int ol_rpc_fs_post(unsigned len,int is_write,OlFsDone done,void *user)
{
	if(!done||!len||len>sizeof B.fs_req||!claim(OL_RPC_EMPTY,OL_RPC_WRITING))return 0;
	fs_done=done;fs_user=user;fs_is_write=is_write;B.fs_len=len;
	uint32_t kind=OL_RPC_FS_REQ;__atomic_store_n(&B.kind,kind,__ATOMIC_RELEASE);
	__atomic_store_n(&B.state,OL_RPC_PENDING,__ATOMIC_RELEASE);
	return 1;
}
/* Some host harnesses link the mailbox without the saved-location tools. */
__attribute__((weak)) void ol_mcp_savedloc_tick(void) {}
void ol_rpc_tick(void)
{
	if(ol_rpc_fs_deliver())return;
	if(__atomic_load_n(&B.kind,__ATOMIC_ACQUIRE)==OL_RPC_FS_REQ)return; /* a posted file request is the loader's turn, not ours */
	/* A reply frame is the loader's work in progress: bridge.c writes kind=FS_RESP before state=DONE, so a tick in
	 * between sees (FS_RESP, PENDING). Leave it alone; the next tick delivers it once the state says DONE. */
	if(__atomic_load_n(&B.kind,__ATOMIC_ACQUIRE)==OL_RPC_FS_RESP)return;
	if(__atomic_load_n(&B.state,__ATOMIC_ACQUIRE)==OL_RPC_EMPTY){
		ol_mcp_savedloc_tick();
		return;
	}
	if(!claim(OL_RPC_PENDING,OL_RPC_HANDLING))return;B.input[sizeof B.input-1]=0;B.length=ol_mcp_dispatch(B.input,B.output,sizeof B.output);__atomic_store_n(&B.state,OL_RPC_DONE,__ATOMIC_RELEASE);
}
