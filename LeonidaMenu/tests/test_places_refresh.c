/* Host test: the refreshed Places tables (tools/gen_places_v06.py) are self-consistent with the layout in types.h. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "tables.h"
int main(void)
{
	assert(sizeof(kPlaceCats) / sizeof(kPlaceCats[0]) == 50 && sizeof(kPlaces) / sizeof(kPlaces[0]) == 1563);
	int seen = 0;
	for (int i = 0; i < 50; ++i) {
		const CategoryRow* c = &kPlaceCats[i];
		assert(c->first == (unsigned)seen && c->text_offset < sizeof kPlaceText);
		const char* name = kPlaceText + c->text_offset;
		assert(*name && memchr(name, 0, sizeof kPlaceText - c->text_offset));
		for (unsigned r = 0; r < c->count; ++r) {
			const PlaceRow* p = &kPlaces[c->first + r];
			assert(p->text_offset < c->text_offset);                       /* fallback name before the category names */
			assert(strlen(kPlaceText + p->text_offset) < 120);
			assert(!p->unknown || p->unknown < c->text_offset);
			assert(p->z == -100000.0f || (p->z > -500.0f && p->z < 2000.0f));
		}
		seen += c->count;
	}
	assert(seen == 1563);
	assert(!strcmp(kPlaceText + kPlaceCats[0].text_offset, "Strip Clubs") && kPlaceCats[0].count == 4 && kPlaceCats[0].label_hash == 0xa82ab263u);
	assert(!strcmp(kPlaceText + kPlaceCats[1].text_offset, "Nightclubs") && kPlaceCats[1].count == 9);
	assert(!strcmp(kPlaceText + kPlaceCats[49].text_offset, "Utilities"));
	assert(!strcmp(kPlaceText + kPlaces[0].text_offset, "Delights Cabaret") && kPlaces[0].label_hash == 0x263e0d6au);
	assert(kPlaces[0].x < -6000.0f && kPlaces[0].y > 3000.0f);
	printf("places refresh ok (50 categories, 1563 rows, blob %zu)\n", sizeof kPlaceText);
	return 0;
}
