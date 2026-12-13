#include <assert.h>
#include <string.h>
#include "../src/menu_lifecycle.h"
int main(void){
 char out[33];const char n[]="0123456789abcdef0123456789abcdef";
 assert(!ol_status_take(out));assert(!ol_status_submit("bad",3));assert(ol_status_submit(n,32));assert(!ol_status_submit(n,32));assert(!ol_status_take(out));
 ol_menu_tick_completed();assert(ol_status_take(out));assert(!strcmp(out,n));assert(!ol_status_take(out));assert(ol_status_submit(n,32));ol_menu_tick_completed();assert(ol_status_take(out));return 0;
}
