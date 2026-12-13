/* Host run for outfit_more.c / playermodel_more.c on a sparse byte map standing in for game + menu memory. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "outfit_extra.h"
#include "outfit_more.h"
#include "playermodel_more.h"
#define MAXB 200000
static uint64_t ka[MAXB]; static uint8_t kv[MAXB]; static int kn;
static uint8_t* cell(uintptr_t a, int make) {
	for (int i = 0; i < kn; i++) if (ka[i] == a) return &kv[i];
	if (!make || kn >= MAXB) return 0;
	ka[kn] = a; kv[kn] = 0; return &kv[kn++];
}
static void wr(uintptr_t a, uint64_t v, int n) { for (int i = 0; i < n; i++) *cell(a + i, 1) = (uint8_t)(v >> (8 * i)); }
static uint64_t rd(uintptr_t a, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) { uint8_t* c = cell(a + i, 0); v |= (uint64_t)(c ? *c : 0) << (8 * i); } return v; }
uint64_t fx_read64(uintptr_t a) { return rd(a, 8); }
uint32_t fx_read32(uintptr_t a) { return (uint32_t)rd(a, 4); }
void fx_write32(uintptr_t a, uint32_t v) { wr(a, v, 4); }
void fx_write16(uintptr_t a, uint16_t v) { wr(a, v, 2); }
void fx_write8(uintptr_t a, uint8_t v) { wr(a, v, 1); }
typedef struct { uint64_t h; int slots; uint64_t a[4]; } Nat;
static Nat nat[64]; static int nn; static uint64_t nat_out0;
void fx_native(uintptr_t h, const uint64_t* a, int s, uint64_t o[4]) {
	if (nn < 64) { nat[nn].h = h; nat[nn].slots = s; for (int i = 0; i < s && i < 4; i++) nat[nn].a[i] = a[i]; nn++; }
	if (o) { o[0] = nat_out0; o[1] = o[2] = o[3] = 0; }
}
static uint64_t next_alloc = 0x70000000;
static uint64_t fcalls[16][3]; static int fc;
uint64_t fx_call(uintptr_t f, const uint64_t* a, int n) {
	if (fc < 16) { fcalls[fc][0] = f; fcalls[fc][1] = n > 0 ? a[0] : 0; fcalls[fc][2] = n > 1 ? a[1] : 0; fc++; }
	if (f == 0x9d0100) { uint64_t r = next_alloc; next_alloc += 0x1000; return r; }
	if (f == 0x985520 || f == 0x4226d0) return 0x60000000;  /* ped info of any id */
	return 0;
}
uintptr_t fx_entity_from_handle(const uint64_t* h) { return h && (h[0] | h[1]) ? 0x50000000 : 0; }
/* unused fx symbols pulled by fx.h users */
uint64_t fx_float(float v) { (void)v; return 0; }

static int ops_log[8]; static char ops_path[8][80]; static int64_t wr_ret;
static int o_open(const char* p, int f, int m) { (void)f; (void)m; strcpy(ops_path[0], p); ops_log[0]++; return 3; }
static int64_t o_write(int fd, const void* b, uint64_t n) { (void)fd; (void)b; ops_log[1]++; return wr_ret < 0 ? wr_ret : (wr_ret ? wr_ret : (int64_t)n); }
static int o_close(int fd) { (void)fd; ops_log[2]++; return 0; }
static int o_mkdir(const char* p, int m) { if (ops_log[3] < 2) strcpy(ops_path[3 + ops_log[3]], p); ops_log[3]++; return m ? 0 : 1; }
static int o_rename(const char* a, const char* b) { strcpy(ops_path[6], a); strcpy(ops_path[7], b); ops_log[4]++; return 0; }

int main(void)
{
	/* model index + info resolvers: bucket = hash % count, stride 0x58 */
	wr(0xe961804, 5, 4);
	uint64_t hash = 0x1234567ull, b = (hash % 5) * 0x58;
	wr(0xe961810 + b, 0x40000000, 8); wr(0xe961820 + b, 0x41000000, 8); wr(0xe96180c + b, 3, 4);
	wr(0x40000000, 11, 8); wr(0x40000008, 22, 8); wr(0x40000010, hash, 8); wr(0x41000008, 777, 4);
	printf("idx %llx\n", (unsigned long long)om_model_index(hash));
	printf("idx2 %llx\n", (unsigned long long)om_model_index(99));
	wr(0xeb58078, 0x42000000, 8); wr(0xeb58058, 0x43000000, 8); wr(0xeb58060, 8, 4);
	wr(0x43000000 + 8 * 5, 0x44000000, 8);       /* table[5] */
	wr(0x42000000 + 0, 0x20, 1);                 /* bit 5 of byte 0 */
	printf("info %llx %llx %llx\n", (unsigned long long)om_info_of(5, 0), (unsigned long long)om_info_of(5, 1), (unsigned long long)om_info_of(6, 1));
	printf("info3fffff %llx\n", (unsigned long long)om_info_of(0x3fffff, 0));
	wr(0x44000068, 0xae2449ef, 4); printf("class %d\n", om_info_class(0x44000000));
	wr(0x44000068, 0xe472b687, 4); printf("class %d\n", om_info_class(0x44000000));
	wr(0x44000068, 1, 4); printf("class %d %d\n", om_info_class(0x44000000), om_info_class(8));
	/* item table */
	const uint32_t* it = om_item_find(2210157834u);
	printf("item %d %u %u\n", it != 0, it ? om_item_type(it) : 99, it ? om_item_flags(it) : 99);
	printf("item0 %d unk %d\n", om_item_find(0) != 0, om_item_find(12345) != 0);
	/* pair list: append with growth, contains */
	uintptr_t obj = 0x48000000;
	wr(obj + 0x48, 0, 4); wr(obj + 0x4c, 0, 4); wr(obj + 0x50, 0, 8);
	printf("app %d %d cap %u cnt %u\n", om_list_append(obj, 7, 70), om_list_append(obj, 8, 80), fx_read32(obj + 0x48), fx_read32(obj + 0x4c));
	printf("has %d %d %d\n", om_list_contains(obj, 7), om_list_contains(obj, 8), om_list_contains(obj, 9));
	uint64_t pp = fx_read64(obj + 0x50);
	printf("pair %x %x %x %x\n", fx_read32(pp), fx_read32(pp + 4), fx_read32(pp + 8), fx_read32(pp + 12));
	/* xorshift */
	uint32_t s = 1; printf("xs %u %u\n", om_xorshift(&s, 0), om_xorshift(&s, 0)); s = 1;
	uint32_t r1 = om_xorshift(&s, 100); printf("xs %u state %u\n", r1, s);
	/* snapshot open: id 3, count 2 */
	nn = 0; nat_out0 = 3;
	wr(0xb506570 + (3 << 7) + 0x50, 0x49000000, 8); wr(0xb506570 + (3 << 7) + 0x4c, 2, 4);
	wr(0x49000000, 0x1111, 8); wr(0x49000008, 0x2222, 8);
	uint64_t h2[2] = {5, 6};
	printf("snap %d id %u pool %llx\n", om_snapshot_open(h2, 0), g_omSnapId, (unsigned long long)g_omSnapPool);
	printf("snapnat %d %llx %d %llx %llx\n", nn, (unsigned long long)nat[0].h, nat[1].slots, (unsigned long long)nat[1].h, (unsigned long long)nat[1].a[2]);
	printf("items %llx %llx\n", (unsigned long long)g_omItems[0], (unsigned long long)g_omItems[1]);
	wr(0xb506570 + (3 << 7) + 0x4c, 0x100, 4); nn = 0;
	printf("snapbad %d natives %d last %llx\n", om_snapshot_open(h2, 0), nn, (unsigned long long)nat[nn - 1].h);
	nat_out0 = 0xffff; nn = 0; printf("snapnone %d natives %d\n", om_snapshot_open(h2, 0), nn);
	/* swap publish / restore / tick */
	OmSwapRec rec; memset(&rec, 0, sizeof rec);
	rec.active = 1; rec.hash = hash; rec.restore = 0xabcdef; rec.index_save = 5; rec.index_want = 9; rec.info = 0x44000000;
	om_swap_publish(1, &rec, 2);
	printf("pub %llx %llx\n", (unsigned long long)fx_read64(0x92000008e0), (unsigned long long)fx_read64(0x92000008e8));
	rec.active = 0; om_swap_publish(1, &rec, 2); printf("pub0 %llx %llx\n", (unsigned long long)fx_read64(0x92000008e0), (unsigned long long)fx_read64(0x92000008e8));
	rec.active = 1;
	wr(0x44000060, hash, 8);
	wr(0x44000068, 1, 4); /* neither class: restore allowed */
	printf("restore %d\n", om_swap_restore(&rec));
	printf("own %llx idx %u\n", (unsigned long long)fx_read64(0x44000060), fx_read32(0x41000000 + 0));
	static OeWalkVoiceRec wv[2];
	nn = 0; nat_out0 = 0;
	wr(0x41000000, 3, 4); rec.hash = hash;
	printf("tickfl %d\n", om_swap_tick_head(&rec, 0, 1000, wv, 1));
	printf("tick2 %d\n", om_swap_tick_head(&rec, 0, 1050, wv, 1));
	printf("tick3 %d natives %d\n", om_swap_tick_head(&rec, 0, 1200, wv, 1), nn);
	/* id table + registry */
	wr(0xb50c730, 0x4a000000, 8); wr(0x4a000000, 4, 4); wr(0x4a000008, 0x4b000000, 8);
	wr(0x4b000000 + 3 * 0x18, 0x103, 4); wr(0x4b000000 + 3 * 0x18 + 0xc, 66, 4); wr(0x4b000000 + 3 * 0x18 + 0x10, 0x4c00, 8);
	uint32_t oc = 0; printf("idt %llx %u\n", (unsigned long long)om_id_table_lookup(0x103, &oc), oc);
	printf("idt0 %llx\n", (unsigned long long)om_id_table_lookup(0x104, &oc));
	/* registry: info 0x60000000: count at +0x160, rows at +0x168 */
	wr(0x60000160, 1, 4); wr(0x60000168, 0x61000000, 8);
	wr(0x61000000, 0x62000000, 8); wr(0x61000008, 0x63000000, 8);
	wr(0x62000054, 0x378ad10c, 4);
	wr(0x63000000, 0xaa, 4); wr(0x63000004, 0xbb, 4); wr(0x63000010, 0xcc, 4);
	int rc = om_registry_collect(h2);
	printf("reg %d %x %x %x %x\n", rc, g_omReg[0].a, g_omReg[0].b, g_omReg[0].c, g_omReg[0].d);
	printf("f378 %x\n", om_reg_find_378(h2));
	/* tattoo remove path: pool of id 3 holds value 0xcc and not hash 0xaa */
	nat_out0 = 1; nn = 0;
	wr(0xb506570 + (3 << 7) + 0x4c, 1, 4); wr(0xb506570 + (3 << 7) + 0x50, 0x49100000, 8); wr(0x49100000, 0xcc, 4);
	printf("tat %d natives %d %llx %llx %llx\n", om_tattoo_remove(h2, 3, 0xaa), nn, (unsigned long long)nat[0].h, (unsigned long long)nat[0].a[1], (unsigned long long)nat[1].h);
	/* config image */
	static uint8_t img[0x890 + 8 * 4];
	for (int i = 0; i < (int)sizeof img; i++) img[i] = (uint8_t)(i * 7);
	printf("fnv %x\n", pmm_fnv1a((const uint8_t*)"a", 1));
	printf("size %u %u\n", pmm_cfg_size(0), pmm_cfg_size(4));
	uint32_t sz = pmm_cfg_finalize(img, 4);
	uint32_t hh; memcpy(&hh, img + 0xc, 4);
	printf("fin %u %llx %u %d\n", sz, (unsigned long long)*(uint64_t*)img, *(uint32_t*)(img + 8), hh == pmm_fnv1a(img + 0x10, 0x880 + 32));
	PmmFileOps ops = {o_open, o_write, o_close, o_mkdir, o_rename};
	printf("save %d open %d write %d close %d mkdir %d ren %d\n", pmm_fav_save(&ops, img, 4), ops_log[0], ops_log[1], ops_log[2], ops_log[3], ops_log[4]);
	printf("paths %s %s %s %s\n", ops_path[3], ops_path[4], ops_path[0], ops_path[7]);
	wr_ret = 5; printf("short %d\n", pmm_write_file(&ops, img, 100));
	wr_ret = -7; printf("neg %d\n", pmm_write_file(&ops, img, 100));
	ops.rename = 0; printf("noop %d\n", pmm_write_file(&ops, img, 100));
	/* target info */
	int ok = 7; wr(0x44000068, 0xe472b687, 4);
	uintptr_t ti = pmm_anim_target_info(0, hash, &ok); printf("tgt %d %d\n", ti != 0, ok);
	return 0;
}
