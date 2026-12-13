#ifndef LEONIDA_MAP_XML_H
#define LEONIDA_MAP_XML_H
#include <stdint.h>

#define MAP_MAX_PLACEMENTS 256u
#define MAP_MAX_FILE (256u * 1024u)
#define MAP_XML_DEPTH 12u
#define MAP_XML_TAG 512u
#define MAP_XML_NAME 48u
#define MAP_XML_TEXT 128u

typedef struct {
    uint64_t model;
    uint32_t initial_handle;
    char hash_name[MAP_XML_TEXT];
    uint8_t frozen, collision_proof;
    float pos[3], rot[3]; /* World xyz; Pitch, Roll, Yaw in degrees. */
} MapPlacement;

typedef struct {
    MapPlacement placement; /* Set on MAP_XML_PLACEMENT; valid until the next placement starts. */
    float reference[3];
    unsigned total, have_reference;
    const char *error;
    /* Internal incremental lexical / structural state. */
    unsigned bytes, depth, lexical, tag_n, text_n, quote, comment_dash;
    unsigned root, declaration, ref_seen, placement_seen;
    struct { char name[MAP_XML_NAME]; unsigned role; } stack[MAP_XML_DEPTH];
    char tag[MAP_XML_TAG], text[MAP_XML_TEXT];
} MapXml;

enum { MAP_XML_ERROR = -1, MAP_XML_MORE = 0, MAP_XML_PLACEMENT = 1 };
void map_xml_init(MapXml *p);
int map_xml_feed(MapXml *p, unsigned char byte);
int map_xml_finish(MapXml *p); /* 1: complete and nonempty. */
#endif
