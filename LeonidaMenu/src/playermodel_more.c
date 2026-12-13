/* Player Model Menu, second pass. Transcribed from leonida06-menu.elf; see playermodel_more.h.
 *
 * EVIDENCE (Favorite current model, 0x5f163 + 0x60c00 + 0x61ba1 + 0x60907 + 0x60933):
 *   0x5f169  header u64 0x15000331464f4c -> menu 0x136d98; count u32 at 0x136da0
 *   0x5f187  esi = 0x880 + 8 * count (hashed length), ebx = 0x890 + 8 * count (file size)
 *   0x5f195  0x60c00(0x136da8, esi) FNV-1a -> u32 at 0x136da4
 *   0x61ba1  file ops table 0x11a420 = {open, write, close, mkdir, rename}; strings: ".tmp" 0xd7b79,
 *            "/data/leonida" 0xd7b7e, "/data/leonida/config" 0xd99c2, path 0xd8f17
 * Animals' lookup (.text 0x5d8..0x65c): hash = *(0xea750 + idx*12), 0x5ef7e then 0x5efe7(*p, 0), class by 0x5f096.
 * Still blocked (not transcribed): 0x61306 (lock / keep look), 0x60e3a (give), 0x30838 (animal task),
 * 0x5f39c engine, 0x5d533 appearance copy. */
#include "playermodel_more.h"

#define D_FN_ENTITY_INFO 0x4226d0u /* site .text 0x623 / 0x71e: plain call, edi = entity +0x9c, no bias */

uint32_t pmm_fnv1a(const uint8_t* p, uint32_t n)
{
	uint32_t h = 0x811c9dc5u;
	for (uint32_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x1000193u; }
	return h;
}

uint32_t pmm_cfg_size(uint32_t count) { return 0x890u + 8u * count; }

static void put32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

uint32_t pmm_cfg_finalize(uint8_t* img, uint32_t count)
{
	for (int i = 0; i < 8; i++) img[i] = (uint8_t)(PMM_CFG_HEADER >> (8 * i));
	put32(img + 8, count);
	put32(img + 0xc, pmm_fnv1a(img + 0x10, 0x880u + 8u * count));
	return pmm_cfg_size(count);
}

int pmm_write_file(const PmmFileOps* ops, const void* img, uint32_t size)
{
	char tmp[64];
	const char* p = PMM_PATH;
	int n = 0;
	if (!ops || !ops->open || !ops->write || !ops->close || !ops->mkdir || !ops->rename) return -1;
	while (*p && n < 50) tmp[n++] = *p++;
	for (const char* t = PMM_TMP; *t; ) tmp[n++] = *t++;
	tmp[n] = 0;
	ops->mkdir("/data/leonida", 0x1ff);
	ops->mkdir("/data/leonida/config", 0x1ff);
	int fd = ops->open(tmp, 0x601, 0x1b6);
	if (fd < 0) return -1;
	int64_t w = ops->write(fd, img, size);
	ops->close(fd);
	if (w != (int64_t)size) return w < 0 ? (int)w : -2;
	return ops->rename(tmp, PMM_PATH);
}

int pmm_fav_save(const PmmFileOps* ops, uint8_t* img, uint32_t count)
{
	uint32_t size = pmm_cfg_finalize(img, count);
	return pmm_write_file(ops, img, size);
}

uintptr_t pmm_anim_target_info(int index, uint64_t hash, int* ok)
{
	uintptr_t info = om_info_of_hash(hash);
	if (ok) *ok = info && om_info_class(info) == index;
	return info;
}

uintptr_t pmm_anim_find_info(const uint64_t handles[2][2], uint32_t want)
{
	for (int i = 0; i < 2; i++) {
		uintptr_t ob = fx_entity_from_handle(handles[i]);
		if (!ob) continue;
		uint64_t a[1] = {fx_read32(ob + 0x9c)}, info = fx_call(D_FN_ENTITY_INFO, a, 1);
		if (!info) continue;
		uint64_t rec = fx_read64((uintptr_t)info + 0x58);
		if (rec && (rec & 7u) == 0 && fx_read32((uintptr_t)rec) == want) return (uintptr_t)info;
	}
	return 0;
}

const char* pmm_row_status(int row)
{
	switch (row) {
	case 0: return "";  /* serialization + file ops callbacks built; the live menu file-op table is not ported */
	case 1: case 2: return "0x61306 refresh + 0x5f39c engine + 0x5d533 appearance copy";
	case 3: return "0x60e3a give engine";
	case 4: return "0x30838 target search/task";
	case 5: case 6: return "";  /* resolver built (pmm_anim_target_info); lifecycle lives in player_model2.c */
	default: return "unknown row";
	}
}
