#include <assert.h>
#include "../src/menu_lifecycle.h"
int main(void){
 assert(!ol_menu_ready());
 ol_menu_tick_completed();
 assert(ol_menu_ready());
 ol_menu_tick_completed();
 assert(ol_menu_ready());
 return 0;
}
