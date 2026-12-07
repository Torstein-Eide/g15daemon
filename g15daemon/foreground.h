#ifndef G15DAEMON_FOREGROUND_H
#define G15DAEMON_FOREGROUND_H

#include <g15daemon.h>

/* Which screen is in front (g15daemon_t.current), and the rules that move
 * it: [Screen Priority] in g15daemon.conf, the cycle key, popup requests
 * and screens closing. Owns lcd_t.usr_foreground/never_select and
 * lcdnode_t.last_priority/return_to. Each function takes lcdlist_mutex
 * itself; it is recursive, so a caller may already hold it. */

/* a new screen, already linked into the list, may take the foreground */
void g15daemon_fg_join(g15daemon_t *masterlist, lcdnode_t *node, const char *name);
/* cycle key: the next selectable screen comes to the front */
void g15daemon_fg_cycle(g15daemon_t *masterlist);
/* CLIENT_CMD_SWITCH_PRIORITIES: bring lcdnode to the front, or give
 * the front back if it is already there */
void g15daemon_fg_request(lcdnode_t *lcdnode);
/* node is about to be unlinked and freed: drop pointers to it and pick
 * the screen that takes its place in front */
void g15daemon_fg_leave(lcdnode_t *node);
/* CLIENT_CMD_IS_FOREGROUND: 1 if node is in front */
int g15daemon_fg_is_front(lcdnode_t *node);
/* CLIENT_CMD_IS_USER_SELECTED: 1 if the user picked node with the cycle key */
int g15daemon_fg_is_user_selected(lcdnode_t *node);
/* CLIENT_CMD_NEVER_SELECT: the cycle key skips node from now on */
void g15daemon_fg_never_select(lcdnode_t *node);

#endif /* G15DAEMON_FOREGROUND_H */
