/* Asynchronous file access for the menu (contract: fs_client.h). A request is a frame (fs_frame.h) built straight into the
 * mailbox's fs_req and posted through tick_rpc.c; the resident loader performs it and the result arrives on a later tick.
 * The game thread never waits: it posts and keeps going. Freestanding, no allocation, no libc. */
#include "fs_client.h"
#include "rpc_box.h"
#include "fs_frame.h"

/* tick_rpc.c owns the mailbox, the outstanding request and the delivery. */
int ol_rpc_fs_post(unsigned len,int is_write,OlFsDone done,void *user);
int ol_rpc_fs_busy(void);
int ol_rpc_fs_deliver(void);

/* Absolute and printable ASCII: every byte fits the frame's JSON string unchanged or escaped. */
static int valid_path(const char *p)
{
	if(!p||*p!='/')return 0;
	for(;*p;p++){unsigned char c=(unsigned char)*p;if(c<0x20||c>0x7e)return 0;}
	return 1;
}
/* Builds the request header (the caller adds "}" and the payload). fs_req is free to use: the box is EMPTY. */
static void begin(OlFfBuf *b,const char *op,const char *path,unsigned offset)
{
	b->buf=(unsigned char *)ol_rpc_box.fs_req;b->cap=sizeof ol_rpc_box.fs_req;
	ol_ff_begin(b);
	ol_ff_lit(b,"{\"op\":\"");ol_ff_lit(b,op);ol_ff_lit(b,"\",\"path\":");ol_ff_json_str(b,path);
	ol_ff_lit(b,"\",\"offset\":");ol_ff_uint(b,offset);
}
static bool post(OlFfBuf *b,int is_write,const void *payload,unsigned len,OlFsDone done,void *user)
{
	if(!ol_ff_end(b,payload,len))return false; /* nothing was claimed: the box is untouched */
	return ol_rpc_fs_post(b->n,is_write,done,user);
}
bool ol_fs_read(const char *path,unsigned offset,unsigned max,OlFsDone done,void *user)
{
	if(!valid_path(path)||!done)return false;
	if(__atomic_load_n(&ol_rpc_box.state,__ATOMIC_ACQUIRE)!=OL_RPC_EMPTY)return false; /* never touch an in-flight frame */
	OlFfBuf b={0,0,0,0};
	begin(&b,"read",path,offset);
	ol_ff_lit(&b,",\"max\":");ol_ff_uint(&b,max);ol_ff_lit(&b,"}");
	return post(&b,0,0,0,done,user);
}
bool ol_fs_write(const char *path,const unsigned char *data,unsigned len,unsigned offset,bool truncate,OlFsDone done,void *user)
{
	if(!valid_path(path)||!done||(len&&!data))return false;
	if(__atomic_load_n(&ol_rpc_box.state,__ATOMIC_ACQUIRE)!=OL_RPC_EMPTY)return false;
	OlFfBuf b={0,0,0,0};
	begin(&b,"write",path,offset);
	ol_ff_lit(&b,",\"len\":");ol_ff_uint(&b,len);
	ol_ff_lit(&b,",\"truncate\":");ol_ff_lit(&b,truncate?"true":"false");ol_ff_lit(&b,"}");
	return post(&b,1,data,len,done,user);
}
/* The header carries no offset or max; the reply has a payload like a read, so it is posted as one (is_write 0). */
bool ol_fs_list(const char *path,OlFsDone done,void *user)
{
	if(!valid_path(path)||!done)return false;
	if(__atomic_load_n(&ol_rpc_box.state,__ATOMIC_ACQUIRE)!=OL_RPC_EMPTY)return false;
	OlFfBuf b={0,0,0,0};
	b.buf=(unsigned char *)ol_rpc_box.fs_req;b.cap=sizeof ol_rpc_box.fs_req;
	ol_ff_begin(&b);
	ol_ff_lit(&b,"{\"op\":\"list\",\"path\":");ol_ff_json_str(&b,path);ol_ff_lit(&b,"}");
	return post(&b,0,0,0,done,user);
}
void ol_fs_tick(void){ol_rpc_fs_deliver();}
bool ol_fs_busy(void){return ol_rpc_fs_busy();}
