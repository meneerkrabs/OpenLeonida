/* VI-Patches Menu rows, transcribed from the v0.6-menu-ELF (BIAS 0x400000 applies only to
   dispatcher addresses; none are called by these rows). */
#include "patches_extra.h"

/* Loader-block and menu-state addresses (menu-ELF virtual addresses / loader constants). */
#define PX_ADDR_FPS_BYTE      0xebbbb08u /* v0.6 0x47ea8 loader byte written by the FPS row */
#define PX_ADDR_FREECAM_FLAG  0xebc7e00u /* v0.6 0x4749a bit 0 = loader freecam capability */
#define PX_FPS_SAVED_OFF      0x18a1d0u  /* v0.6 0x47e1a 4 saved words of 0xd4040 pointers */
#define PX_FPS_SAVED_BYTE     0x18a1e4u  /* v0.6 0x47e84 */
#define PX_FPS_TABLE          0x115b10u  /* v0.6 0x47ecb 4 rows * 16 bytes */
#define PX_FPS_PTRS           0xd4040u   /* v0.6 0x47ee1 */
#define PX_TRIPLE_TABLE       0x11a3b0u  /* v0.6 0x4784d resolution, preset, ultrawide */
#define PX_FREECAM_ROW        0x184f90u  /* v0.6 0x4745d row value */
#define PX_FREECAM_PREV       0x18a1b0u  /* v0.6 0x47464 */
#define PX_LOADER_MAGIC       0x534d5654u /* v0.6 0x47535 "TVMS" block magic at +0x1000 */

static const uint32_t kFpsTable[4][4] = {
	{0, 0, 0, 0},
	{0x28, 0x61a8, 0x39aec33eu, 0x39aec33eu},   /* choice 1: 40 FPS (25000 us) */
	{0, 0, 0x39aec33eu, 0x39aec33eu},           /* choice 2: keep saved first two words */
	{0x3c, 0x411a, 0x39aec33eu, 0x39aec33eu},   /* choice 3: 60 (16666 us) */
};

const uint32_t* patches_extra_fps_preset(uint32_t choice) { return kFpsTable[choice & 3u]; }

uint8_t patches_extra_fps_byte(uint32_t choice, uint8_t saved)
{
	uint32_t ecx = choice == 3 ? 0xffu : saved;
	return (uint8_t)(choice == 1 ? 3u : ecx);
}

int32_t patches_extra_bit(int row, int32_t value)
{
	switch (row) {
	case PX_FPS:        return value == 1 ? 13 : -1;           /* + value in bits 22..23 */
	case PX_RESOLUTION: return value ? 13 + value : -1;        /* 14 / 15 */
	case PX_PROPRESET:  return value ? 15 + value : -1;        /* 16 / 17 */
	case PX_ULTRAWIDE:  return value ? 17 + value : -1;        /* 18 / 19 */
	case PX_SKIPLOGOS:  return value ? 20 : -1;
	case PX_WEATHER:    return value <= 1 ? 11 + value : -1;   /* 2 = Off: no bit */
	case PX_NOBLOOM:    return value ? 4 : -1;
	case PX_FREECAM:    return value ? 8 : -1;
	case PX_LUCIA:      return value ? 8 + value : -1;         /* 9 / 10 */
	case PX_NOCLOTHING: return value ? 21 : -1;
	case PX_CLOSEFIX:   return value ? 6 : -1;
	default:            return -1;
	}
}

const char* patches_extra_blocker(int row)
{
	switch (row) {
	case PX_FPS: return "loader must publish FPS magic after timing/driver check";
	case PX_RESOLUTION: return "loader startup caller + persisted bits 14/15";
	case PX_PROPRESET: return "build gate + exclusive boot bits 16/17 (VP_taa/VP_pssr)";
	case PX_ULTRAWIDE: return "boot bits 18/19 + VP_uw21/VP_uw32 hooks";
	case PX_SKIPLOGOS: return "boot bit 20 consumed before VP_nologo";
	case PX_WEATHER: return "loader Weather/Classic/Off transition (VP_weather, VP_wxclassic)";
	case PX_NOBLOOM: return "VP_nobloom loader install/readback, shared lens-flare site";
	case PX_FREECAM: return "VP_freecam loader capability (flag 0xebc7e00 bit0) + camera ownership";
	case PX_LUCIA: return "VP_mandy/VP_vicky loader state";
	case PX_NOCLOTHING: return "loader consumption of boot bit 21 + hotkey gate test";
	case PX_CLOSEFIX: return "VP_closefix loader ordering/readback before story mode";
	default: return "unknown row";
	}
}
