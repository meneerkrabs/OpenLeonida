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
	if(f < 10) *p++ = '0';
	if(f){ char fd[8]; int k = 0; while(f){ fd[k++] = (char)('0' + f % 10); f /= 10; } while(k && p < end) *p++ = fd[--k]; }
	return p;
}
/* Result of the last save_location write, for the next saved_locations call. */
static char save_status[80] = "none";
static void saved_cb(const OlFsResult *r, void *user){
	(void)user; char *p = save_status, *e = save_status + sizeof save_status - 1;
	const char *s = !r->ok ? "error: " : "ok ";
	while(*s && p < e) *p++ = *s++;
	if(!r->ok){ s = r->error ? r->error : "?"; while(*s && p < e) *p++ = *s++; }
	*p = 0;
	if(r->ok) savedloc_reload();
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
		if(eq(rs, "true") || !savedloc_ready()) savedloc_reload();
		if(!savedloc_ready()){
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
			static char path[160], data[512];
			if(!fname(ns,nm,sizeof nm) || !num(xs,&x) || !num(ys,&y) || !num(zs,&z) || !tp_floor_target(x,y,z)){
				if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"save_location needs a name of 1..48 letters, digits, spaces, - or _ and in-range numeric x,y,z\"}]}}")) { return 0; }
				*pp = p; return 1;
			} else {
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
				if(!ok || !ol_fs_write(path,(const unsigned char*)data,(unsigned)(w - data),0,true,saved_cb,0)){
					if(!add(&p,end,",\"result\":{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"file service busy; try again\"}]}}")) return 0;
					*pp = p; return 1;
				} else {
					if(!add(&p,end,",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"saving ")) return 0;
					if(!add(&p,end,path) || !add(&p,end,"; saved_locations shows it after the write\"}]}}")) return 0;
					*pp = p; return 1;
				}
			}
	}
	return 0;
}
