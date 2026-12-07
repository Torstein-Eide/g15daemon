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
 */

#include <string.h>
#include <pthread.h>
#include <libg15.h>
#include <g15daemon.h>
#include "screen.h"

void g15daemon_screen_update(lcd_t *lcd, const unsigned char *buf, unsigned int len) {
	pthread_mutex_lock(&lcdlist_mutex);
	if(memcmp(lcd->buf, buf, len) != 0) {
		memcpy(lcd->buf, buf, len);
		g15daemon_send_refresh(lcd);
	}
	pthread_mutex_unlock(&lcdlist_mutex);
}

void g15daemon_screen_set_mkeys(lcd_t *lcd, unsigned int mkeys) {
	int direct;
	pthread_mutex_lock(&lcdlist_mutex);
	lcd->mkey_state = mkeys;
	lcd->state_changed = 1;
	direct = lcd->masterlist->remote_keyhandler_sock == lcd->connection;
	pthread_mutex_unlock(&lcdlist_mutex);
	if(direct) {
		pthread_mutex_lock(&g15lib_mutex);
		setLEDs(mkeys);
		pthread_mutex_unlock(&g15lib_mutex);
	}
}

unsigned char g15daemon_screen_set_contrast(lcd_t *lcd, unsigned int contrast) {
	unsigned char old;
	pthread_mutex_lock(&lcdlist_mutex);
	old = lcd->contrast_state;
	lcd->contrast_state = contrast;
	lcd->state_changed = 1;
	pthread_mutex_unlock(&lcdlist_mutex);
	return old;
}

void g15daemon_screen_set_keyhandler(g15daemon_t *masterlist, int sock) {
	pthread_mutex_lock(&lcdlist_mutex);
	masterlist->remote_keyhandler_sock = sock;
	pthread_mutex_unlock(&lcdlist_mutex);
}

void g15daemon_screen_clear_keyhandler(g15daemon_t *masterlist, int sock) {
	pthread_mutex_lock(&lcdlist_mutex);
	if(masterlist->remote_keyhandler_sock == sock)
		masterlist->remote_keyhandler_sock = 0;
	pthread_mutex_unlock(&lcdlist_mutex);
}
