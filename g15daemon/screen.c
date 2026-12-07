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
