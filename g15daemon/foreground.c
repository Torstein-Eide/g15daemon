/*
 * This file is part of g15daemon.
 *
 * g15daemon is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * g15daemon is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with g15daemon; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * (c) 2006-2021 Mike Lampard, Philip Lawatsch, Daniel Menelkir and others
 *
 */

#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <g15daemon.h>
#include <libg15.h>
#include "foreground.h"

extern unsigned int cycle_key;

/* whether a name can be remembered in [Screen Priority] - peer_ident's
 * "peer <ip>:<port>" fallback changes on every connect, and the config
 * parser (uf_conf_open) splits keys on ':'/'=' and treats any line with
 * ']' as a section header */
static int screen_name_trackable(const char *name) {
	return name && name[0] && strncmp(name, "peer ", 5) != 0 &&
		!strpbrk(name, ":=[]\n");
}

/* lcdlist_mutex must be held. Copies the name into buf, returns NULL if
 * there is none */
static const char *last_selected_screen(g15daemon_t *masterlist, char *buf, size_t len) {
	if(!g15daemon_cfg_has_key(masterlist->screen_cfg, "Last Selected"))
		return NULL;
	g15daemon_cfg_read_string(masterlist->screen_cfg, "Last Selected", "", buf, len);
	if(!screen_name_trackable(buf))
		return NULL;
	return buf;
}

/* lcdlist_mutex must be held. Remember the screen the user picked with the
 * cycle key, so a known client (re)connecting later doesn't take the LCD
 * away from it - see g15daemon_fg_join() */
static void remember_selected_screen(g15daemon_t *masterlist, lcd_t *lcd) {
	char buf[96];
	const char *name = g15daemon_screen_name(lcd);
	const char *prev = last_selected_screen(masterlist, buf, sizeof(buf));
	const char *key = cycle_key == G15_KEY_MR ? "MR" : "L1";
	if(!screen_name_trackable(name) || (prev && !strcmp(prev, name))) {
		g15daemon_log(LOG_NOTICE, "%s pressed, changing to screen \"%s\"", key, name);
		return;
	}
	g15daemon_log(LOG_NOTICE, "%s pressed, changing to screen \"%s\", saving new preferred screen", key, name);
	g15daemon_cfg_write_string(masterlist->screen_cfg, "Last Selected", (char*)name);
}

/* lcdlist_mutex must be held. Returns 1 the first time `name` is seen in
 * this run, 0 after. Popup clients (g15notifications, g15media toasts)
 * reconnect for every popup, so their joins are logged at NOTICE once and
 * at INFO after that - otherwise each toast left a line in the journal. */
static int first_registration(const char *name) {
	static char seen[32][64];
	static int nseen;
	int i;
	for(i = 0; i < nseen; i++)
		if(!strcmp(seen[i], name))
			return 0;
	if(nseen < 32)
		snprintf(seen[nseen++], sizeof(seen[0]), "%s", name);
	return 1;
}

/* lcdlist_mutex must be held. Returns 1 if the new client may take the
 * foreground: anonymous clients (old behaviour) and apps never seen before
 * do, as does the screen the user last selected with the cycle key. Any
 * other known app joins in the background while that selection is
 * connected - so at boot, with the clock as the user's last pick, g15stats
 * starting later doesn't replace it. Known apps and the last pick are kept
 * in g15daemon.conf's [Screen Priority], written back at clean shutdown.
 * The decision is logged at LOG_NOTICE, visible without -d (repeat joins
 * of the same app at LOG_INFO, see first_registration()). Popup
 * clients that must show over the user's pick ask for it explicitly with
 * CLIENT_CMD_SWITCH_PRIORITIES (G15_EVENT_REQ_PRIORITY in main.c). */
static int may_take_foreground(g15daemon_t *masterlist, const char *name, int *is_selected) {
	char key[96], buf[96];
	const char *selected;
	lcdnode_t *scan;

	*is_selected = 0;
	if(!screen_name_trackable(name) || masterlist->screen_cfg == NULL)
		return 1;
	snprintf(key, sizeof(key), "Known.%s", name);
	if(!g15daemon_cfg_has_key(masterlist->screen_cfg, key)) {
		g15daemon_cfg_write_string(masterlist->screen_cfg, key, "Yes");
		g15daemon_log(LOG_NOTICE, "New screen \"%s\" takes the foreground", name);
		return 1;
	}
	selected = last_selected_screen(masterlist, buf, sizeof(buf));
	if(selected == NULL)
		return 1;
	if(!strcmp(selected, name)) {
		*is_selected = 1;
		return 1;
	}
	/* once around the circular list (tail -> ... -> head -> tail) */
	scan = masterlist->tail;
	do {
		if(!strcmp(g15daemon_screen_name(scan->lcd), selected)) {
			g15daemon_log(first_registration(name) ? LOG_NOTICE : LOG_INFO,
				      "New screen registered, \"%s\"", name);
			return 0;
		}
		scan = scan->next;
	} while(scan != masterlist->tail);
	return 1;
}

void g15daemon_fg_join(g15daemon_t *masterlist, lcdnode_t *node, const char *name) {
	int take_front, is_selected;
	pthread_mutex_lock(&lcdlist_mutex);
	take_front = may_take_foreground(masterlist, name, &is_selected);
	node->return_to = take_front ? masterlist->current : NULL;
	if(take_front) {
		if(is_selected) {
			masterlist->current->lcd->usr_foreground = 0;
			node->lcd->usr_foreground = 1;
		}
		masterlist->current = node;
	}
	pthread_mutex_unlock(&lcdlist_mutex);
}

/* cycle through connected client displays */
void g15daemon_fg_cycle(g15daemon_t *masterlist){
	lcdnode_t *current_screen = NULL;
	unsigned long laps = 0;
	pthread_mutex_lock(&lcdlist_mutex);
	skip:
		current_screen = masterlist->current;
		g15daemon_send_event(current_screen->lcd, G15_EVENT_VISIBILITY_CHANGED, SCR_HIDDEN);
	do{
		masterlist->current->lcd->usr_foreground=0;
		if(masterlist->tail == masterlist->current){
			masterlist->current = masterlist->head;
		}
		else{
			masterlist->current = masterlist->current->prev;
		}
	}
	while (current_screen != masterlist->current);
	if(masterlist->tail == masterlist->current) {
		masterlist->current = masterlist->head;
	}
	else {
		masterlist->current = masterlist->current->prev;
	}
	/* skip never_select screens, but give up after one lap - if every
	 * screen is never_select this looped forever with the lock held */
	if(masterlist->current->lcd->never_select==1 && ++laps <= masterlist->numclients + 1) {
		goto skip;
	}
	masterlist->current->last_priority =  masterlist->current;
	/* the draw thread then applies its own contrast and M-key LEDs */
	masterlist->current->lcd->state_changed = 1;
	remember_selected_screen(masterlist, masterlist->current->lcd);
	masterlist->current->lcd->usr_foreground=1;
	g15daemon_send_event(masterlist->current->lcd, G15_EVENT_VISIBILITY_CHANGED, SCR_VISIBLE);
	pthread_mutex_unlock(&lcdlist_mutex);
}

void g15daemon_fg_request(lcdnode_t *lcdnode) {
	/* client wants to switch priorities */
	pthread_mutex_lock(&lcdlist_mutex);
	if(lcdnode->list->current != lcdnode){
		lcdnode->last_priority = lcdnode->list->current;
		/* a popup that asked for the foreground (it joined
		 * behind the user's pick - see
		 * g15daemon_fg_join()) hands the LCD back
		 * to this screen when it disconnects */
		lcdnode->return_to = lcdnode->list->current;
		lcdnode->list->current = lcdnode;
		lcdnode->lcd->state_changed = 1;
		g15daemon_log(LOG_INFO, "Screen \"%s\" requested the foreground, covering \"%s\"",
			      g15daemon_screen_name(lcdnode->lcd),
			      g15daemon_screen_name(lcdnode->return_to->lcd));
	}
	else {
		if(lcdnode->list->current == lcdnode->last_priority){
			lcdnode->list->current = lcdnode->list->current->prev;
		}
		else{
		if(lcdnode->last_priority != NULL) {
			lcdnode->list->current = lcdnode->last_priority;
			lcdnode->last_priority = NULL;
		}
		else
		lcdnode->list->current = lcdnode->list->current->prev;
		}
		lcdnode->list->current->lcd->state_changed = 1;
		g15daemon_log(LOG_INFO, "Screen \"%s\" gave up the foreground to \"%s\"",
			      g15daemon_screen_name(lcdnode->lcd),
			      g15daemon_screen_name(lcdnode->list->current->lcd));
	}
	pthread_mutex_unlock(&lcdlist_mutex);
	g15daemon_send_refresh((lcd_t*)lcdnode->list->current->lcd);
}

void g15daemon_fg_leave(lcdnode_t *oldnode) {
	g15daemon_t *masterlist;
	pthread_mutex_lock(&lcdlist_mutex);
	masterlist = oldnode->list;
	/* clear any other node's last_priority pointing at oldnode - otherwise
	 * it's left dangling once oldnode is freed, and a later
	 * g15daemon_fg_request() on that node can write the stale pointer into
	 * masterlist->current, causing a use-after-free crash far away from
	 * here (see keyboard_watch_thread/g15daemon_fg_cycle). */
	/* same for return_to, except it inherits oldnode's own return_to so
	 * a chain of stacked popups still unwinds to the original screen */
	{
		lcdnode_t *scan = oldnode->next;
		while(scan != oldnode) {
			if(scan->last_priority == oldnode)
				scan->last_priority = NULL;
			if(scan->return_to == oldnode)
				scan->return_to = oldnode->return_to;
			scan = scan->next;
		}
	}
	if(masterlist->current == oldnode) {
		if(oldnode->return_to != NULL && oldnode->return_to != oldnode) {
			masterlist->current = oldnode->return_to;
		}
		else if(masterlist->current!=masterlist->head){
			masterlist->current = oldnode->next;
		}
		else {
			masterlist->current = oldnode->prev;
		}
		masterlist->current->lcd->state_changed = 1;
		g15daemon_log(LOG_INFO, "Screen \"%s\" closed, returning to \"%s\"",
			      g15daemon_screen_name(oldnode->lcd),
			      g15daemon_screen_name(masterlist->current->lcd));
	}
	pthread_mutex_unlock(&lcdlist_mutex);
}

int g15daemon_fg_is_front(lcdnode_t *node) {
	int front;
	pthread_mutex_lock(&lcdlist_mutex);
	front = node->list->current == node;
	pthread_mutex_unlock(&lcdlist_mutex);
	return front;
}

int g15daemon_fg_is_user_selected(lcdnode_t *node) {
	int selected;
	pthread_mutex_lock(&lcdlist_mutex);
	selected = node->lcd->usr_foreground == 1;
	pthread_mutex_unlock(&lcdlist_mutex);
	return selected;
}

void g15daemon_fg_never_select(lcdnode_t *node) {
	pthread_mutex_lock(&lcdlist_mutex);
	node->lcd->never_select = 1;
	pthread_mutex_unlock(&lcdlist_mutex);
}
