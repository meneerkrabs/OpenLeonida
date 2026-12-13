#include "animation_input.h"

static int name_byte(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '@';
}

int ol_animation_input_parse(const char *text, size_t len, OlAnimationInput *out)
{
    if (!text || !out || len > OL_ANIMATION_INPUT_MAX_BYTES)
        return 0;

    size_t dict_len = 0;
    while (dict_len < len && name_byte((unsigned char)text[dict_len]))
        ++dict_len;
    if (dict_len == 0 || dict_len == len || text[dict_len] != ' ')
        return 0;

    size_t clip_start = dict_len + 1;
    while (clip_start < len && text[clip_start] == ' ')
        ++clip_start;
    if (clip_start == len)
        return 0;
    for (size_t i = clip_start; i < len; ++i)
        if (!name_byte((unsigned char)text[i]))
            return 0;

    for (size_t i = 0; i < dict_len; ++i)
        out->dict[i] = text[i];
    out->dict[dict_len] = '\0';
    for (size_t i = clip_start; i < len; ++i)
        out->clip[i - clip_start] = text[i];
    out->clip[len - clip_start] = '\0';
    return 1;
}