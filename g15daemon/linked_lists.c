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
 * This daemon listens on localhost port 15550 for client connections,
 * and arbitrates LCD display.  Allows for multiple simultaneous clients.
 * Client screens can be cycled through by pressing the 'L1' key.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <g15daemon.h>
#include <libg15.h>
#include "foreground.h"

/* utility_funcs.c - an array, not a pointer: declaring it as a pointer
 * only worked because the code took its address */
extern const plugin_info_t generic_info[];

/* definition (storage) for the process-wide mutex declared extern in
 * g15daemon.h - see the comment there for why this must not be static */
pthread_mutex_t lcdlist_mutex;

lcd_t static * ll_create_lcd () {
	lcd_t *lcd = g15daemon_xmalloc (sizeof (lcd_t));
	lcd->max_x = LCD_WIDTH;
	lcd->max_y = LCD_HEIGHT;
	lcd->mkey_state = 0;
	lcd->contrast_state = G15_CONTRAST_MEDIUM;
	lcd->state_changed = 1;
	lcd->usr_foreground = 0;
	lcd->g15plugin = g15daemon_xmalloc(sizeof (plugin_s));
	lcd->g15plugin->plugin_handle = NULL;
	lcd->g15plugin->info = (plugin_info_t*)generic_info;
	return (lcd);
}

static void ll_quit_lcd (lcd_t * lcd) {
	free (lcd->g15plugin);
	free (lcd);
}

/* initialise a new masterlist, and add an initial node at the tail (used for the clock) */
g15daemon_t *ll_lcdlist_init () {
	g15daemon_t *masterlist = NULL;
	{
		/* recursive: the keyboard thread holds it while dispatching a
		 * key, and the cycle key / priority requests lock it again */
		pthread_mutexattr_t attr;
		pthread_mutexattr_init(&attr);
		pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
		pthread_mutex_init(&lcdlist_mutex, &attr);
		pthread_mutexattr_destroy(&attr);
	}
	pthread_mutex_lock(&lcdlist_mutex);
	masterlist = g15daemon_xmalloc(sizeof(g15daemon_t));
	masterlist->head = g15daemon_xmalloc(sizeof(lcdnode_t));
	masterlist->tail = masterlist->head;
	masterlist->current = masterlist->head;
	masterlist->head->lcd = ll_create_lcd();
	masterlist->head->lcd->mkey_state = 0;
	masterlist->head->lcd->masterlist = masterlist;
	/* first screen is the clock/menu */
	masterlist->head->lcd->g15plugin->info = NULL;
	masterlist->head->prev = masterlist->head;
	masterlist->head->next = masterlist->head;
	masterlist->head->list = masterlist;
	masterlist->keyboard_handler = NULL;
	masterlist->uinput_fd = -1;
	masterlist->numclients = 0;
	pthread_mutex_unlock(&lcdlist_mutex);
	return masterlist;
}

/* stable name used to remember a screen across reconnects/restarts: the
 * resolved process name for net clients, the plugin name (e.g. "Clock")
 * for loaded LCD plugins */
const char *g15daemon_screen_name(lcd_t *lcd) {
	if(lcd->client_name[0])
		return lcd->client_name;
	/* nodes without a loaded plugin point info at generic_info
	 * ("BackwardCompatible") - only use the name once a plugin has been
	 * memcpy'd in (g15_plugins.c) */
	if(lcd->g15plugin->plugin_handle && lcd->g15plugin->info && lcd->g15plugin->info->name)
		return lcd->g15plugin->info->name;
	return "clock";
}

lcdnode_t *g15daemon_lcdnode_add(g15daemon_t **masterlist) {
	return g15daemon_lcdnode_add_named(masterlist, NULL);
}

lcdnode_t *g15daemon_lcdnode_add_named(g15daemon_t **masterlist, const char *name) {
	lcdnode_t *new = NULL;
	pthread_mutex_lock(&lcdlist_mutex);
	new = g15daemon_xmalloc(sizeof(lcdnode_t));
	new->prev = (*masterlist)->head;
	new->next = (*masterlist)->tail;
	new->lcd = ll_create_lcd();
	new->lcd->masterlist = (*masterlist);
	if(name)
		snprintf(new->lcd->client_name, sizeof(new->lcd->client_name), "%s", name);
	new->last_priority = NULL;
	new->list = *masterlist;
	(*masterlist)->head->next=new;
	(*masterlist)->head = new;
	(*masterlist)->head->list = *masterlist;
	g15daemon_fg_join(*masterlist, new, name);
	(*masterlist)->numclients++;
	pthread_mutex_unlock(&lcdlist_mutex);
	return new;
}

void g15daemon_lcdnode_remove (lcdnode_t *oldnode) {
	g15daemon_t **masterlist = NULL;
	lcdnode_t **prev = NULL;
	lcdnode_t **next = NULL;
	pthread_mutex_lock(&lcdlist_mutex);
	masterlist = &oldnode->list;
	prev = &oldnode->prev;
	next = &oldnode->next;
	g15daemon_fg_leave(oldnode);
	ll_quit_lcd(oldnode->lcd);
	(*masterlist)->numclients--;
	if((*masterlist)->head!=oldnode){
		(*next)->prev = oldnode->prev;
		(*prev)->next = oldnode->next;
	}
	else{
		(*prev)->next = (*masterlist)->tail;
		(*masterlist)->head = oldnode->prev;
	}
	g15daemon_send_refresh((*masterlist)->current->lcd);
	free(oldnode);
	pthread_mutex_unlock(&lcdlist_mutex);
}

void ll_lcdlist_destroy(g15daemon_t **masterlist) {
	int i = 0;
	while ((*masterlist)->head != (*masterlist)->tail) {
		i++;
		g15daemon_lcdnode_remove((*masterlist)->head);
	}
	free((*masterlist)->tail->lcd);
	free((*masterlist)->tail);
	free(*masterlist);
	pthread_mutex_destroy(&lcdlist_mutex);
}

