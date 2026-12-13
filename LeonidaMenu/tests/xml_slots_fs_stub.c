#include "fs_client.h"
#include <string.h>
static OlFsDone callback;
static void* opaque;
char xml_slots_test_path[128];
unsigned xml_slots_test_offset;
bool ol_fs_busy(void) { return callback != 0; }
bool ol_fs_read(const char* path, unsigned offset, unsigned max, OlFsDone done, void* user)
{
    if (callback || strlen(path) >= sizeof xml_slots_test_path || !max) return false;
    strcpy(xml_slots_test_path, path);
    xml_slots_test_offset = offset;
    callback = done;
    opaque = user;
    return true;
}
void xml_slots_test_reply(const char* data, unsigned len, unsigned total, bool ok)
{
    if (!callback) return;
    OlFsDone done = callback;
    callback = 0;
    OlFsResult reply = {ok, ok ? 0 : "open", (const unsigned char*)data, len, total};
    done(&reply, opaque);
}
