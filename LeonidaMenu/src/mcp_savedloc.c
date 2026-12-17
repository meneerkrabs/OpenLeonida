/* Menu MCP tools for the saved teleport locations (Teleport > Saved locations): list them, and write one as
 * Leonida v0.6 XML. The name comes from the Mac, which is what stands in for the PS5 keyboard of v0.6. */
#include "mcp_json.h"
#include "savedloc.h"
#include "tp_safety.h"
#include "fs_client.h"
/* Fixed-point text for a coordinate: two decimals, rounding half away from zero. Returns the end. */
static char *coord(char *p, char *end, double v){
	int neg = v < 0; if(neg) v = -v;
	unsigned long long c = (unsigned long long)(v * 100.0 + 0.5), w = c / 100, f = c % 100;
	char d[24]; int n = 0;
	do { d[n++] = (char)('0' + w % 10); w /= 10; } while(w);
	if(neg) *p++ = '-';
	while(n && p < end) *p++ = d[--n];
	if(p < end) *p++ = '.';
	if(p < end) *p++ = (char)('0' + f / 10);
	if(p < end) *p++ = (char)('0' + f % 10);
	return p;
}
/* Owned by the menu tick. Keep the buffers until the write callback, even after posting. */
static char path[160], data[512], save_status[80] = "none";
static unsigned save_len, save_id;
static int posted, reload_pending;

static char *decimal(char *p, unsigned v){
	char d[10]; int n = 0;
	do { d[n++] = (char)('0' + v % 10); v /= 10; } while(v);
	while(n) *p++ = d[--n];
	return p;
}
static void saved_cb(const OlFsResult *r, void *user){
	(void)user;
	char *p = save_status, *end = save_status + sizeof save_status - 1;
	if(r->ok && r->len == save_len){
		add(&p,end,"ok id="); p = decimal(p,save_id);
		add(&p,end," bytes="); p = decimal(p,r->len);
		reload_pending = 1;
	} else {
		add(&p,end,"error id="); p = decimal(p,save_id);
		add(&p,end,": "); add(&p,end,r->ok ? "short write" : (r->error ? r->error : "?"));
	}
	*p = 0;
	if(!savedloc_ready()) reload_pending = 1;
	save_len = 0;
	posted = 0;
}
void ol_mcp_savedloc_tick(void){
	if(save_len){
		if(posted) return;
		posted = 1;
		if(!ol_fs_write(path,(const unsigned char*)data,save_len,0,true,saved_cb,0)) posted = 0;
	} else if(reload_pending && savedloc_reload()) reload_pending = 0;
}
/* A file name from the Mac: 1..48 bytes of letters, digits, space, '-' or '_' (no escapes), so it is safe in a
 * path and inside a double-quoted XML attribute. */
static int fname(Slice v, char *out, unsigned cap){
	if(!v.s || v.e - v.s < 3 || *v.s != '"' || (unsigned)(v.e - v.s - 2) >= cap) return 0;
	unsigned n = 0;
	for(const char *q = v.s + 1; q < v.e - 1; q++){
		char c = *q;
		if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_')) return 0;
		out[n++] = c;
	}
	out[n] = 0; return n > 0;
}

int ol_mcp_extra(const char *ns, const char *ne, const char *as, const char *ae, char **pp, char *end)
{
	char *p = *pp;
	Slice name = {ns, ne}, args = {as, ae};
	if(!as || !ae) args.s = args.e = "";
	if(eq(name, "saved_locations")) {
			/* "reload": true re-reads the folder first (the answer is "listing" until that is done); a save reloads by itself */
		Slice rs = field(args, "reload");
		if(tok(rs, "true") || (!savedloc_ready() && !ol_fs_busy())) reload_pending = 1;
#ifndef OL_TICK_RPC
		/* Direct dispatch has no mailbox tick and can service the request immediately. */
		ol_mcp_savedloc_tick();
#endif
		if(reload_pending || !savedloc_ready()){
			if(!add(&p, end, ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"listing\"}]}}")) return 0;
			*pp = p; return 1;
		}
		/* The menu has two leading actions and one trailing status row. */
			char d[12], *dec = d + 11; *dec = 0; int c = savedloc_count() - 3; unsigned u = (unsigned)(c < 0 ? 0 : c); do{ *--dec = (char)(48 + u % 10); u /= 10; } while(u);
			if(!add(&p, end, ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"count=") || !add(&p, end, dec) || !add(&p, end, " last_save=") || !add(&p, end, save_status)) return 0;
			for(int i = 0; i < c; i++){
				SavedLoc loc; if(!savedloc_get(i + 2, &loc)) return 0;
				char x[32], y[32], z[32]; *coord(x, x + sizeof x, loc.x) = 0; *coord(y, y + sizeof y, loc.y) = 0; *coord(z, z + sizeof z, loc.z) = 0;
				if(!add(&p, end, "\\n") || !add(&p, end, loc.name) || !add(&p, end, "|") || !add(&p, end, x) || !add(&p, end, "|") || !add(&p, end, y) || !add(&p, end, "|") || !add(&p, end, z)) return 0;
			}
			if(!add(&p, end, "\"}]}}")) return 0;
			*pp = p; return 1;
	}
	if(eq(name,"save_location")){
			Slice ns=field(args,"name"), xs=field(args,"x"), ys=field(args,"y"), zs=field(args,"z");
			double x,y,z; char nm[64];
			if(!fname(ns,nm,sizeof nm) || !num(xs,&x) || !num(ys,&y) || !num(zs,&z) || !tp_floor_target(x,y,z)){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"save_location needs a name of 1..48 letters, digits, spaces, - or _ and in-range numeric x,y,z\"}]}}")) { return 0; }
				*pp = p; return 1;
			} else {
				if(save_len){
					if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"save_location busy\"}]}}")) return 0;
					*pp = p; return 1;
				}
				char *q = path, *qe = path + sizeof path, *w = data, *we = data + sizeof data;
				const char *dir = SAVEDLOC_PATH "/";
				while(*dir && q < qe) *q++ = *dir++;
				for(const char *s = nm; *s && q < qe;) *q++ = *s++;
				const char *ext = ".xml"; while(*ext && q < qe) *q++ = *ext++; *q = 0;
				const char *pre = "<Teleports version=\"2\"><Location name=\"";
				const char *mid = "\" author=\"Hermes\" x=\"", *sep = "\" y=\"", *sep2 = "\" z=\"", *post = "\" heading=\"0.0\" /></Teleports>";
				int ok = 1;
				for(const char *s = pre; ok && *s;) ok = w < we && (*w++ = *s++);
				for(const char *s = nm; ok && *s;) ok = w < we && (*w++ = *s++);
				for(const char *s = mid; ok && *s;) ok = w < we && (*w++ = *s++);
				if(ok){ if(w + 32 > we) ok = 0; else w = coord(w, we, x); }
				for(const char *s = sep; ok && *s;) ok = w < we && (*w++ = *s++);
				if(ok){ if(w + 32 > we) ok = 0; else w = coord(w, we, y); }
				for(const char *s = sep2; ok && *s;) ok = w < we && (*w++ = *s++);
				if(ok){ if(w + 32 > we) ok = 0; else w = coord(w, we, z); }
				for(const char *s = post; ok && *s;) ok = w < we && (*w++ = *s++);
				if(!ok) return 0;
				char status[32] = "queued id=";
				*decimal(status + sizeof "queued id=" - 1,save_id + 1) = 0;
				if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"") ||
				   !add(&p,end,status) || !add(&p,end,"\"}]}}")) return 0;
				++save_id;
				save_len = (unsigned)(w - data);
				char *dst = save_status;
				add(&dst,save_status + sizeof save_status - 1,status); *dst = 0;
				*pp = p; return 1;
			}
	}
	return 0;
}
