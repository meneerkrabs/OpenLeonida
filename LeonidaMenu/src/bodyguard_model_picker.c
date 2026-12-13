/* Bodyguard "Pick model": de Model Changer-lijst uit de al geporte tabellen.
 *
 * Geen nieuwe data en geen nieuwe game-aanroepen: de categorieen komen uit kModelCats en de
 * modellen uit kModels (tables/decoded.c, uit de v0.6-image). De namen komen uit kModelText via
 * dezelfde helpers die de rest van het menu gebruikt (cat_name, game_name), dus een model dat
 * het spel kent heet hier hetzelfde als elders in het menu.
 */
#include "bodyguard_model_picker.h"

#include "items.h"
#include "tables.h"

static int s_cat;

int bodyguard_model_picker_page(int page) { return page == BMP_CATS_PAGE || page == BMP_MODELS_PAGE; }

int bodyguard_model_picker_cat(void) { return s_cat; }

void bodyguard_model_picker_select(int cat)
{
	if (cat < 0 || cat >= (int)(sizeof kModelCats / sizeof kModelCats[0])) return;
	s_cat = cat;
}

int bodyguard_model_picker_count(int page)
{
	if (page == BMP_CATS_PAGE) return (int)(sizeof kModelCats / sizeof kModelCats[0]);
	if (page != BMP_MODELS_PAGE) return 0;
	if (s_cat < 0 || s_cat >= (int)(sizeof kModelCats / sizeof kModelCats[0])) return 0;
	return kModelCats[s_cat].count;
}

const char* bodyguard_model_picker_title(int page) { return page == BMP_CATS_PAGE ? BMP_CATS_TITLE : BMP_MODELS_TITLE; }

/* copy met een harde grens: een label dat niet past wordt afgekapt en blijft geldig. */
static void copy(char* dst, int cap, const char* src)
{
	if (!dst || cap <= 0) return;
	int n = 0;
	if (src) {
		while (src[n] && n < cap - 1) {
			dst[n] = src[n];
			++n;
		}
	}
	dst[n] = 0;
}

int bodyguard_model_picker_item(int page, int index, MenuItem* item, char* label)
{
	const int cap = 256; /* gelijk aan de labelbuffer van de menu-aanroepers */
	if (!item) return 0;
	if (page == BMP_CATS_PAGE) {
		if (index < 0 || index >= (int)(sizeof kModelCats / sizeof kModelCats[0])) return 0;
		const CategoryRow* row = &kModelCats[index];
		*item = (MenuItem){.type = 1, .page = BMP_MODELS_PAGE, .arg = index, .label = label};
		char num[12];
		/* geen snprintf in een freestanding build: het aantal met de hand achter de naam zetten. */
		unsigned v = (unsigned)row->count;
		int k = 0;
		num[k++] = '(';
		char tmp[10];
		int t = 0;
		do { tmp[t++] = (char)('0' + v % 10u); v /= 10u; } while (v && t < (int)sizeof tmp);
		while (t > 0) num[k++] = tmp[--t];
		num[k++] = ')';
		num[k] = 0;
		copy(label, cap, cat_name(kModelText + row->text_offset, row->label_hash));
		int used = 0;
		while (label[used]) ++used;
		for (int i = 0; num[i] && used + 1 < cap; ++i) label[used++] = num[i];
		label[used] = 0;
		return 1;
	}
	if (page != BMP_MODELS_PAGE) return 0;
	if (s_cat < 0 || s_cat >= (int)(sizeof kModelCats / sizeof kModelCats[0])) return 0;
	const CategoryRow* cat = &kModelCats[s_cat];
	if (index < 0 || index >= (int)cat->count) return 0;
	int n = (int)cat->first + index;
	if (n < 0 || n >= (int)(sizeof kModels / sizeof kModels[0])) return 0;
	*item = (MenuItem){.type = 0, .action = 58 /* BODYGUARD_ACTION_EXTRA */, .arg = BMP_ARG_BASE + n, .label = label};
	copy(label, cap, game_name(kModels[n].label_hash, kModelText + kModels[n].text_offset));
	return 1;
}
