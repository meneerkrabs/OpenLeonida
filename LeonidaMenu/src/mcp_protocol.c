/* Bounded JSON-RPC endpoint for the menu's own tools. Freestanding; the transport supplies one
 * NUL-terminated frame and ol_mcp_dispatch runs inside the menu's script tick, so tool handlers may
 * call menu/native functions directly. One request per call; no allocation. */
#include <stdint.h>

#include "menu_lifecycle.h"
#include "natives.h"
#include "tp_safety.h"

/* Menu actions, implemented in the menu; the host test build links stubs. */
extern int ol_action_teleport(float x, float y, float z);
extern int ol_action_walk(float x, float y, float z, float speed);
/* Call any game native by handler address with raw 64-bit slots (float slots are zero-extended
 * binary32). Result lanes are returned as four uint64 values. Returns 0 on a rejected request. */
extern int ol_action_native(uintptr_t handler, const uint64_t *args, int slots, uint64_t out[4]);
extern uint8_t ol_scratch[0x400];
extern int ol_action_scratch_write(uint32_t off, const uint8_t *p, uint32_t n);
extern int ol_action_scratch_read(uint32_t off, uint8_t *p, uint32_t n);
extern uint64_t ol_action_call_fn(uintptr_t fn, const uint64_t *args, int n);

#include "mcp_json.h"
#include "spooner_spawn.h"
#include "mcp_map.h"

/* Scratch fields are JSON integers. Check each digit before any conversion. */
static int scratch_size(Slice v, uint32_t *out){
	if(!v.s || v.s>=v.e || (*v.s=='0' && v.e-v.s>1)) return 0;
	uint32_t n=0;
	for(const char *p=v.s;p<v.e;p++){
		if(*p<'0' || *p>'9') return 0;
		n=n*10+(unsigned)(*p-'0');
		if(n>sizeof ol_scratch) return 0;
	}
	*out=n; return 1;
}

/* One slot: hex or decimal, f:binary32, or @scratch offset. */
static int slot(Slice v, uint64_t *out){
	if(!v.s || v.e-v.s<3 || *v.s!='"') return 0;
	const char *s=v.s+1, *e=v.e-1;
	int at=0; if(s<e && *s=='@'){ at=1; s++; }
	if(!at && e-s>2 && s[0]=='f' && s[1]==':'){
		double d; Slice f={s+2,e};
		if(!num(f,&d) || d < -__FLT_MAX__ || d > __FLT_MAX__) return 0;
		float fl=(float)d; uint32_t b; __builtin_memcpy(&b,&fl,4); *out=b; return 1;
	}
	int hex=0; if(e-s>2 && s[0]=='0' && (s[1]=='x'||s[1]=='X')){ s+=2; hex=1; }
	uint64_t x=0; int any=0;
	for(const char *p=s;p<e;p++){
		int d;
		if(*p>='0'&&*p<='9') d=*p-'0';
		else if(hex && *p>='a'&&*p<='f') d=*p-'a'+10;
		else if(hex && *p>='A'&&*p<='F') d=*p-'A'+10;
		else return 0;
		unsigned base = hex ? 16 : 10;
		if(x > (UINT64_MAX - (unsigned)d) / base) return 0;
		x = x*base + (unsigned)d; any=1;
	}
	if(!any || (at && x>=sizeof ol_scratch)) return 0;
	*out = at ? (uint64_t)(uintptr_t)(ol_scratch + x) : x; return 1;
}

/* Parse a JSON array of slot strings. Returns the count, or -1. */
static int slots(Slice arr, uint64_t *out, int max){
	if(!arr.s) return 0;
	Reader r={arr.s,arr.e}; if(!eat(&r,'[')) return -1;
	if(eat(&r,']')) return 0;
	int n=0;
	do{ ws(&r); Slice v={r.p,0}; if(!val(&r,0)) return -1; v.e=r.p;
		if(n==max) return -1;
		if(!slot(v,&out[n])) return -1;
		++n;
	} while(eat(&r,','));
	return n;
}

/* Append a literal or a signed decimal to q. */
static char* fmt_u(char* q, const char* s){ while(*s) *q++=*s++; return q; }
static char* fmt_i(char* q, int32_t v){ unsigned u = v<0 ? 0u-(unsigned)v : (unsigned)v; char d[12]; int n=0;
	do{ d[n++]=(char)(48+u%10); u/=10; }while(u); if(v<0) *q++='-'; while(n) *q++=d[--n]; return q; }

/* Hex digit value, or -1. */
static int nib(char c){ if(c>='0'&&c<='9') return c-'0'; if(c>='a'&&c<='f') return c-'a'+10; if(c>='A'&&c<='F') return c-'A'+10; return -1; }

/* Decode a JSON string of hex bytes into buf. Returns the byte count, or -1. */
static int hexbytes(Slice v, uint8_t *buf, int max){
	if(!v.s || v.e-v.s<3 || *v.s!='"') return -1;
	const char *s=v.s+1, *e=v.e-1;
	if(((e-s)&1) || (e-s)/2 > max) return -1;
	int n=0;
	for(const char *q=s;q<e;q+=2){
		int hi=nib(q[0]), lo=nib(q[1]);
		if(hi<0||lo<0) return -1;
		buf[n++]=(uint8_t)(hi<<4|lo);
	}
	return n;
}

/* Extra tools live in mcp_savedloc.c; host harnesses that do not link it answer "Unknown tool". Writes the
 * ",\"result\":{...}}" tail. Returns 1 when it answered. */
int ol_mcp_extra(const char *ns, const char *ne, const char *as, const char *ae, char **p, char *end);
/* Default when mcp_savedloc.c is not linked (host harnesses): nothing answered. */
__attribute__((weak)) int ol_mcp_extra(const char *ns, const char *ne, const char *as, const char *ae, char **p, char *end)
{ (void)ns; (void)ne; (void)as; (void)ae; (void)p; (void)end; return 0; }

/* Menu row tools live in mcp_menu.c (menu_page, menu_set, menu_run, menu_state); same contract as ol_mcp_extra. */
int ol_mcp_menu(const char *ns, const char *ne, const char *as, const char *ae, char **p, char *end);
/* Default when mcp_menu.c is not linked (host harnesses): nothing answered. */
__attribute__((weak)) int ol_mcp_menu(const char *ns, const char *ne, const char *as, const char *ae, char **p, char *end)
{ (void)ns; (void)ne; (void)as; (void)ae; (void)p; (void)end; return 0; }
/* Map loader tools (map_load, map_status) live in mcp_map.c; weak default for host harnesses that do not link it. */
__attribute__((weak)) int ol_mcp_map(Slice name, Slice args, char **p, char *end)
{ (void)name; (void)args; (void)p; (void)end; return 0; }

#ifdef OL_VO_RELAY
int ol_mcp_vo(Slice name, Slice args, char **out, char *end);
#endif

int ol_mcp_dispatch(const char *line, char *out, unsigned cap)
{
	if(!line||!out||cap<2) return -1;
	unsigned n=0; while(n<4096&&line[n]) n++; if(n==4096) return -1;
	Reader r={line,line+n};
	if(!val(&r,0)) return -1;
	ws(&r);
	if(r.p!=r.end) return -1;
	Slice obj={line,r.end}, id=field(obj,"id"), m=field(obj,"method"), par=field(obj,"params");
	if(!eq(field(obj,"jsonrpc"),"2.0")) return -1;
	if(!id.s) return 0;                 /* notification: no reply */
	if(id.e-id.s>80) return -1;
	if(*id.s!='"'){ const char *i=id.s; if(i<id.e&&*i=='-') i++; if(i==id.e) return -1; for(;i<id.e;i++) if(*i<'0'||*i>'9') return -1; }

	char *p=out, *end=out+cap-1;
	if(!add(&p,end,"{\"jsonrpc\":\"2.0\",\"id\":")) return -1;
	if(!addn(&p,end,id.s,id.e)) return -1;

	if(eq(m,"initialize")){
		if(!add(&p,end,",\"result\":{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"OpenLeonidaMenu\",\"version\":\"0.1\"}}}")) return -1;
	} else if(eq(m,"ping")){
		if(!add(&p,end,",\"result\":{}}")) return -1;
	} else if(eq(m,"tools/list")){
		if(!add(&p,end,",\"result\":{\"tools\":["
			"{\"name\":\"menu_status\",\"description\":\"Completed menu tick and challenge.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"nonce\":{\"type\":\"string\",\"pattern\":\"^[0-9a-f]{32}$\"}},\"required\":[\"nonce\"],\"additionalProperties\":false}},"
			"{\"name\":\"teleport\",\"description\":\"Teleport the player to x,y,z (metres, Z up).\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"x\":{\"type\":\"number\"},\"y\":{\"type\":\"number\"},\"z\":{\"type\":\"number\"}},\"required\":[\"x\",\"y\",\"z\"],\"additionalProperties\":false}},"
			"{\"name\":\"native_call\",\"description\":\"Native at address; raw slots: 0x.., decimal, 'f:1.5' float; four result lanes.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"handler\":{\"type\":\"string\"},\"args\":{\"type\":\"array\",\"maxItems\":16,\"items\":{\"type\":\"string\"}}},\"required\":[\"handler\"],\"additionalProperties\":false}},"
			"{\"name\":\"scratch_write\",\"description\":\"Hex bytes into the scratch buffer.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"offset\":{\"type\":\"integer\"},\"hex\":{\"type\":\"string\"}},\"required\":[\"offset\",\"hex\"],\"additionalProperties\":false}},"
			"{\"name\":\"spooner_spawn\",\"description\":\"Queue a model 3 m ahead of the player, Z -0.9 m.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"model\":{\"type\":\"string\"}},\"required\":[\"model\"],\"additionalProperties\":false}},"
			"{\"name\":\"spooner_spawn_status\",\"description\":\"Creator state and handle.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false}},"
			"{\"name\":\"map_load\",\"description\":\"Queue an XML map by name.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"}},\"required\":[\"name\"],\"additionalProperties\":false}},"
			"{\"name\":\"map_status\",\"description\":\"Map.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false}},"
#ifdef OL_VO_RELAY
			"{\"name\":\"vo_status\",\"description\":\"Relay.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false}},"
"{\"name\":\"vo_session\",\"description\":\"VO op.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"op\":{\"type\":\"string\"},\"name\":{\"type\":\"string\"},\"password\":{\"type\":\"string\"},\"id\":{\"type\":\"integer\"},\"text\":{\"type\":\"string\"}}}},"
#endif
			"{\"name\":\"scratch_read\",\"description\":\"Hex bytes from the scratch buffer.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"offset\":{\"type\":\"integer\"},\"len\":{\"type\":\"integer\"}},\"required\":[\"offset\",\"len\"],\"additionalProperties\":false}},"
			"{\"name\":\"call_fn\",\"description\":\"Call a function; @N is a scratch pointer.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"handler\":{\"type\":\"string\"},\"args\":{\"type\":\"array\",\"items\":{\"type\":\"string\"}}},\"required\":[\"handler\"],\"additionalProperties\":false}},"
			"{\"name\":\"saved_locations\",\"description\":\"Saved teleports; reload=true refreshes.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"reload\":{\"type\":\"boolean\"}},\"additionalProperties\":false}},"
			"{\"name\":\"save_location\",\"description\":\"Save a named teleport as XML.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"name\":{\"type\":\"string\"},\"x\":{\"type\":\"number\"},\"y\":{\"type\":\"number\"},\"z\":{\"type\":\"number\"}},\"required\":[\"name\",\"x\",\"y\",\"z\"],\"additionalProperties\":false}},"
			"{\"name\":\"menu_page\",\"description\":\"List a menu page: row|type|action|arg|value|label per line; first pages on\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"page\":{\"type\":\"integer\"},\"first\":{\"type\":\"integer\"}},\"required\":[\"page\"],\"additionalProperties\":false}},"
			"{\"name\":\"menu_set\",\"description\":\"Set a toggle, slider or choice row.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"page\":{\"type\":\"integer\"},\"row\":{\"type\":\"integer\"},\"value\":{\"type\":\"integer\"}},\"required\":[\"page\",\"row\",\"value\"],\"additionalProperties\":false}},"
			"{\"name\":\"menu_run\",\"description\":\"Run an action row like an OK press.\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"page\":{\"type\":\"integer\"},\"row\":{\"type\":\"integer\"}},\"required\":[\"page\",\"row\"],\"additionalProperties\":false}},"
			"{\"name\":\"menu_state\",\"description\":\"Menu open flag, page, selection, depth\",\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false}}"
			"]}}")) return -1;
	} else if(eq(m,"tools/call")){
		Slice name=field(par,"name"), args=field(par,"arguments");
		if(eq(name,"menu_status")){
			Slice ch=field(args,"nonce");
			char nonce[33]={0};
			if(!ch.s||ch.e-ch.s!=34||*ch.s!='"'||!ol_menu_status_reply(ch.s+1,32,nonce)){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"Invalid challenge or menu not ready\"}]}}")) return -1;
			} else {
				/* continuity marker: first accepted challenge of this menu instance */
				static char session[33];
				if(!session[0]) for(unsigned i=0;i<33;i++) session[i]=nonce[i];
				char dig[11], *dec=dig+10; *dec=0; unsigned t=ol_menu_tick_count(); do{ *--dec=(char)(48+t%10); t/=10; }while(t);
				if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"menu_ready=true nonce=")) return -1;
				if(!add(&p,end,nonce)||!add(&p,end," session=")||!add(&p,end,session)||!add(&p,end," tick=")||!add(&p,end,dec)) return -1;
				if(!add(&p,end,"\"}]}}")) return -1;
			}
		} else if(eq(name,"teleport")){
			Slice xs=field(args,"x"), ys=field(args,"y"), zs=field(args,"z");
			Slice ws=field(args,"walk"), ss=field(args,"speed");
			int walk=tok(ws,"true");
			double dsp=1.4;
			double x,y,z;
			if(!num(xs,&x)||!num(ys,&y)||!num(zs,&z)||!(walk ? tp_position(x,y,z) : tp_floor_target(x,y,z))){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"teleport needs finite x,y,z within +/-50000 m (floor z <= 49999)\"}]}}")) return -1;
			} else if(walk && !(ol_action_walk((float)x,(float)y,(float)z, num(ss,&dsp) ? (float)dsp : 1.4f))){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"walk needs a player ped\"}]}}")) return -1;
			} else if(walk){
				if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"walk queued\"}]}}")) return -1;
			} else if(!ol_action_teleport((float)x,(float)y,(float)z)){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"menu not ready\"}]}}")) return -1;
			} else {
				if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"teleport queued x=")) return -1;
				if(!addn(&p,end,xs.s,xs.e)||!add(&p,end," y=")||!addn(&p,end,ys.s,ys.e)||!add(&p,end," z=")||!addn(&p,end,zs.s,zs.e)) return -1;
				if(!add(&p,end,"\"}]}}")) return -1;
			}
		} else if(eq(name,"native_call")){
			Slice hs=field(args,"handler"), as=field(args,"args");
			uint64_t sl[OL_NATIVE_MAX_SLOTS]={0}, handler=0, res[4]={0};
			int n;
			if(!hs.s || !slot(hs,&handler) || !handler){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"native_call needs a handler address\"}]}}")) return -1;
			} else if((n=slots(as,sl,sizeof sl / sizeof *sl))<0){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"expected at most 16 slots: 0x.., decimal, f:1.5 or @N\"}]}}")) return -1;
			} else if(!ol_action_native(handler,sl,n,res)){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"native call rejected\"}]}}")) return -1;
			} else {
				static const char hexd[]="0123456789abcdef";
				char nb[11], lb[17];
				if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"handler=")) return -1;
				nb[0]='0'; nb[1]='x';
				for(int i=0;i<8;i++) nb[2+i]=hexd[(handler>>(uint64_t)(28-4*i))&15];
				nb[10]=0;
				if(!add(&p,end,nb)) return -1;
				for(int i=0;i<4;i++){
					if(!add(&p,end,i?",":" lanes=")) return -1;
					for(int j=0;j<16;j++) lb[j]=hexd[(res[i]>>(uint64_t)(60-4*j))&15];
					lb[16]=0;
					if(!add(&p,end,lb)) return -1;
				}
				if(!add(&p,end,"\"}]}}")) return -1;
			}
		} else if(eq(name,"scratch_write")){
			Slice os=field(args,"offset"), hs=field(args,"hex");
			uint32_t od; static uint8_t buf[0x400]; int n;
			if(!scratch_size(os,&od) || (n=hexbytes(hs,buf,sizeof buf))<=0 ||
			   (unsigned)n>sizeof buf-od || !ol_action_scratch_write(od,buf,(uint32_t)n)){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"scratch_write needs offset and an even hex string\"}]}}")) return -1;
			} else {
				char d[12], *q=d+11; *q=0; unsigned t=(unsigned)n; do{ *--q=(char)(48+t%10); t/=10; }while(t);
				if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"written ")) return -1;
				if(!add(&p,end,q)||!add(&p,end," bytes\"}]}}")) return -1;
			}
		} else if(eq(name,"spooner_spawn")){
			/* Spooner object creator: the pad hook never calls the game, so the request is only queued here and
			 * driven by spooner_spawn_tick() on the script thread (teleport_tick). */
			Slice ms=field(args,"model"); uint64_t model=0;
			int queued = slot(ms,&model) ? spooner_spawn_request(model) : 0;
			char d[40], *q=d; const char *s = queued ? "queued=1" : "queued=0";
			while(*s) *q++=*s++;
			*q=0;
			if(!add(&p,end,queued ? ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"" : ",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"")) return -1;
			if(!add(&p,end,d)||!add(&p,end,"\"}]}}")) return -1;
		} else if(eq(name,"spooner_spawn_status")){
			char d[96], *q=d; int st=spooner_spawn_state(), ls=spooner_spawn_last_status(); uint64_t h[2]; spooner_spawn_handle(h);
			q=fmt_u(q,"state="); q=fmt_i(q,st); q=fmt_u(q," last_status="); q=fmt_i(q,ls); q=fmt_u(q," handle=");
			static const char hx2s[]="0123456789abcdef";
			for(int j=0;j<16;j++) *q++=hx2s[(h[1]>>(uint64_t)(60-4*j))&15];
			*q++=','; for(int j=0;j<16;j++) *q++=hx2s[(h[0]>>(uint64_t)(60-4*j))&15]; *q=0;
			if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"")) return -1;
			if(!add(&p,end,d)||!add(&p,end,"\"}]}}")) return -1;
		} else if(eq(name,"scratch_read")){
			Slice os=field(args,"offset"), ls=field(args,"len");
			uint32_t od,ld; static uint8_t buf[0x400];
			if(!scratch_size(os,&od)||!scratch_size(ls,&ld)||!ld) {
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"scratch_read needs offset and len\"}]}}")) return -1;
			} else if(ld>sizeof buf-od || !ol_action_scratch_read(od,buf,ld)){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"range outside the scratch buffer\"}]}}")) return -1;
			} else {
				static const char hx[]="0123456789abcdef";
				if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"hex=")) return -1;
				for(uint32_t i=0;i<ld;i++){
					char b[3]; b[0]=hx[buf[i]>>4]; b[1]=hx[buf[i]&15]; b[2]=0;
					if(!add(&p,end,b)) return -1;
				}
				if(!add(&p,end,"\"}]}}")) return -1;
			}
		} else if(eq(name,"call_fn")){
			Slice hs=field(args,"handler"), as=field(args,"args");
			uint64_t sl[8]={0}, fn=0; int n;
			if(!hs.s || !slot(hs,&fn) || !fn){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"call_fn needs a function address\"}]}}")) return -1;
			} else if((n=slots(as,sl,6))<0){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"bad slot string; use 0x.., decimal, f:1.5 or @N\"}]}}")) return -1;
			} else {
				uint64_t rax=ol_action_call_fn((uintptr_t)fn,sl,n);
				static const char hx2[]="0123456789abcdef"; char hb[17];
				for(int j=0;j<16;j++) hb[j]=hx2[(rax>>(uint64_t)(60-4*j))&15];
				hb[16]=0;
				if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"rax=")) return -1;
				if(!add(&p,end,hb)||!add(&p,end,"\"}]}}")) return -1;
			}
#ifdef OL_VO_RELAY
		} else if(eq(name,"vo_status") || eq(name,"vo_session")){
			if(!ol_mcp_vo(name,args,&p,end)) return -1;
#endif
		} else if(eq(name,"map_load") || eq(name,"map_status")){
			if(!ol_mcp_map(name, args, &p, end)) return -1;
		} else if(ol_mcp_menu(name.s, name.e, args.s, args.e, &p, end)){
			/* answered by the menu row tools (menu_page, menu_set, menu_run, menu_state) */
		} else if(ol_mcp_extra(name.s, name.e, args.s, args.e, &p, end)){
			/* answered by the extra tools (saved_locations, save_location) */		} else {
			if(!add(&p,end,",\"error\":{\"code\":-32602,\"message\":\"Unknown tool\"}}")) return -1;
		}
	} else {
		if(!add(&p,end,",\"error\":{\"code\":-32601,\"message\":\"Unknown method\"}}")) return -1;
	}
	*p=0; return (int)(p-out);
}
