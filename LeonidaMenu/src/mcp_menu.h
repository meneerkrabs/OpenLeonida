/* Menu MCP tools that read and drive menu rows without a controller: menu_page, menu_set, menu_run, menu_state.
 * Called by ol_mcp_dispatch (mcp_protocol.c) right next to ol_mcp_extra, so everything here runs inside the
 * menu's script tick and may call the pad handler's own functions (get_item, go, run_action) directly. */
#ifndef LEONIDA_MCP_MENU_H
#define LEONIDA_MCP_MENU_H

/* Same contract as ol_mcp_extra: ns..ne is the tool name as a JSON string token (quotes included), as..ae the
 * "arguments" value (both null when the request had none). Returns 1 when it answered and then *p is past the
 * ",\"result\":{...}}" tail it wrote; returns 0 with *p untouched when the tool is not one of these, or when the
 * reply would not fit before end (then nothing was changed in the menu either). */
int ol_mcp_menu(const char *ns, const char *ne, const char *as, const char *ae, char **p, char *end);

/* The title the header shows for a page. To be provided by gfx_tick.c as a non-static accessor for its
 * static tick_title() (see INTEGRATION.md); may return null. */
const char *menu_page_title(int page);

#endif
