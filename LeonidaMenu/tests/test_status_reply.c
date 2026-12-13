#include <assert.h>
#include <string.h>
#include "../src/menu_lifecycle.h"
int main(void){
 char out[33]; const char challenge[]="abcd1234abcd1234abcd1234abcd1234";
 assert(!ol_menu_status_reply(challenge,32,out));
 ol_menu_tick_completed();
 assert(!ol_menu_status_reply(challenge,31,out));
 assert(!ol_menu_status_reply("Zbcd1234abcd1234abcd1234abcd1234",32,out));
 assert(ol_menu_status_reply(challenge,32,out));assert(!strcmp(challenge,out));
 return 0;
}
