#ifndef LEONIDA_MCP_JSON_H
#define LEONIDA_MCP_JSON_H
/* Minimal freestanding JSON reader/writer helpers shared by the menu's MCP tools (header-only). */
#include <stdint.h>
typedef struct { const char *s, *e; } Slice;
typedef struct { const char *p, *end; } Reader;

static inline void ws(Reader *r){ while(r->p<r->end && (*r->p==' '||*r->p=='\n'||*r->p=='\t'||*r->p=='\r')) r->p++; }
static inline int eat(Reader *r, char c){ ws(r); if(r->p>=r->end||*r->p!=c) return 0; r->p++; return 1; }
static inline int string(Reader *r){ if(!eat(r,'"')) return 0; while(r->p<r->end){ unsigned char c=*r->p++; if(c=='"') return 1; if(c<32) return 0; if(c=='\\'){ if(r->p==r->end) return 0; r->p++; } } return 0; }
static inline int val(Reader *r, int d){ ws(r); if(d>12||r->p==r->end) return 0; char c=*r->p; if(c=='"') return string(r); if(c=='{'||c=='['){ char end=c=='{'?'}':']'; r->p++; if(eat(r,end)) return 1; do{ if(c=='{'&&(!string(r)||!eat(r,':'))) return 0; if(!val(r,d+1)) return 0; }while(eat(r,',')); return eat(r,end); } const char *p=r->p; while(r->p<r->end){ c=*r->p; if(c==','||c=='}'||c==']'||c<=32) break; r->p++; } return p!=r->p; }
static inline int eq(Slice v, const char *k){ if(!v.s||v.e-v.s<2||*v.s!='"') return 0; const char *p=v.s+1; while(*k&&p<v.e-1&&*k==*p){ k++; p++; } return !*k&&p==v.e-1; }
static inline Slice field(Slice obj, const char *name){ Slice none={0,0}, found=none; if(!obj.s) return none; Reader r={obj.s,obj.e}; if(!eat(&r,'{')) return none; do{ ws(&r); Slice k={r.p,0}; if(!string(&r)) break; k.e=r.p; if(!eat(&r,':')) break; ws(&r); Slice v={r.p,0}; if(!val(&r,0)) break; v.e=r.p; if(eq(k,name)){ if(found.s) return none; found=v; } }while(eat(&r,',')); return found; }

/* JSON number slice -> double, freestanding. 1 on a clean full-slice parse. */
static inline int num(Slice v, double *out){
	const char *p=v.s, *e=v.e; if(!p||p>=e) return 0;
	int neg=0; if(*p=='-'){ neg=1; p++; } else if(*p=='+') p++;
	double x=0; int any=0;
	while(p<e && *p>='0'&&*p<='9'){ x=x*10+(*p-'0'); p++; any=1; }
	if(p<e && *p=='.'){ p++; double f=0.1; while(p<e && *p>='0'&&*p<='9'){ x+=(*p-'0')*f; f*=0.1; p++; any=1; } }
	if(p<e && (*p=='e'||*p=='E')){ p++; int es=0; if(p<e&&*p=='-'){ es=1; p++; } else if(p<e&&*p=='+') p++; int ex=0, d=0; while(p<e && *p>='0'&&*p<='9'){ if(ex>(308-(*p-'0'))/10) return 0; ex=ex*10+(*p-'0'); p++; d=1; } if(!d) return 0; double m=1; for(int i=0;i<ex;i++) m*=10; if(es) x/=m; else x*=m; }
	if(!any||p!=e||!__builtin_isfinite(x)) return 0;
	*out = neg?-x:x; return 1;
}

static inline int add(char **p, char *end, const char *s){ while(*s){ if(*p==end) return 0; *(*p)++=*s++; } return 1; }
static inline int addn(char **p, char *end, const char *s, const char *se){ while(s<se){ if(*p==end) return 0; *(*p)++=*s++; } return 1; }
/* Bare JSON token compare: true/false/numbers are not strings, so eq() does not apply. */
static inline int tok(Slice v, const char *k){ if(!v.s) return 0; const char *p=v.s; while(*k && p<v.e && *k==*p){ k++; p++; } return !*k && p==v.e; }

#endif
