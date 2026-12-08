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

#include <pthread.h>
#include <libg15.h>
#include <g15daemon.h>
#include "backlight.h"

/* set the configured level, or with none configured adopt whatever the
 * light is at now (as left by the kernel, the light key or a previous run)
 * instead of forcing it */
unsigned int g15daemon_initial_backlight(int configured, unsigned int which) {
	if(configured >= 0) {
		if(which == G15_BACKLIGHT_LCD)
			setLCDBrightness(configured);
#if LIBG15_VERSION >= 1200
		else
			setKBBrightness(configured);
#endif
		return configured;
	}
#if LIBG15_VERSION >= 1202
	{
		unsigned int level;
		int ret = (which == G15_BACKLIGHT_LCD) ? getLCDBrightness(&level) : getKBBrightness(&level);
		if(ret == G15_NO_ERROR)
			return level > G15_BRIGHTNESS_BRIGHT ? G15_BRIGHTNESS_BRIGHT : level;
	}
#endif
	return G15_BRIGHTNESS_MEDIUM;	/* unknown - assume the old default */
}

/* Serializes backlight state changes from the net plugin's client threads,
 * the keyboard thread and the logind plugin, so a state update and its
 * hardware write can't interleave with another one. Taken before
 * g15lib_mutex, never while holding it. */
static pthread_mutex_t backlight_mutex = PTHREAD_MUTEX_INITIALIZER;

/* push the lights in the G15_BACKLIGHT_* mask 'which' to the hardware -
 * only those, so a light g15daemon isn't changing (the keyboard one, which
 * UPower/GNOME manage on idle) isn't rewritten under another program.
 * backlight_mutex must be held */
static void apply_backlight(g15daemon_t *masterlist, unsigned int which) {
	unsigned int lcd_level = (masterlist->backlight_idle & G15_BACKLIGHT_LCD) ?
		G15_BRIGHTNESS_DARK : masterlist->lcd_backlight_state;
	unsigned int kb_level = (masterlist->backlight_idle & G15_BACKLIGHT_KB) ?
		G15_BRIGHTNESS_DARK : masterlist->kb_backlight_state;

	pthread_mutex_lock(&g15lib_mutex);
	if(which & G15_BACKLIGHT_LCD)
		setLCDBrightness(lcd_level);
#if LIBG15_VERSION >= 1200
	if(which & G15_BACKLIGHT_KB)
		setKBBrightness(kb_level);
#endif
	pthread_mutex_unlock(&g15lib_mutex);
}

/* Adopt levels changed outside g15daemon - the kernel driver handles the
 * light key itself, and UPower/desktop power managers may claim
 * g15::kbd_backlight - so the status line shows the real levels and
 * waking from idle restores what the user actually set. Skipped for a
 * light forced dark on purpose. backlight_mutex must be held. */
static void read_backlight(g15daemon_t *masterlist) {
#if LIBG15_VERSION >= 1202
	unsigned int lcd = masterlist->lcd_backlight_state;
	unsigned int kb = masterlist->kb_backlight_state;

	if((masterlist->backlight_idle & (G15_BACKLIGHT_LCD|G15_BACKLIGHT_KB)) ==
	   (G15_BACKLIGHT_LCD|G15_BACKLIGHT_KB))
		return;
	pthread_mutex_lock(&g15lib_mutex);
	if((masterlist->backlight_idle & G15_BACKLIGHT_LCD) ||
	   getLCDBrightness(&lcd) != G15_NO_ERROR || lcd > G15_BRIGHTNESS_BRIGHT)
		lcd = masterlist->lcd_backlight_state;
	if((masterlist->backlight_idle & G15_BACKLIGHT_KB) ||
	   getKBBrightness(&kb) != G15_NO_ERROR || kb > G15_BRIGHTNESS_BRIGHT)
		kb = masterlist->kb_backlight_state;
	pthread_mutex_unlock(&g15lib_mutex);
	if(lcd != masterlist->lcd_backlight_state || kb != masterlist->kb_backlight_state) {
		g15daemon_log(LOG_INFO, "Backlight changed outside g15daemon: LCD %u -> %u, keyboard %u -> %u",
			      masterlist->lcd_backlight_state, lcd, masterlist->kb_backlight_state, kb);
		masterlist->lcd_backlight_state = lcd;
		masterlist->kb_backlight_state = kb;
	}
#else
	(void)masterlist;
#endif
}

unsigned int g15daemon_set_backlight(g15daemon_t *masterlist, unsigned int which, unsigned int level) {
	unsigned int prev;

	if(level > G15_BRIGHTNESS_BRIGHT)
		level = G15_BRIGHTNESS_BRIGHT;

	pthread_mutex_lock(&backlight_mutex);
	prev = (which & G15_BACKLIGHT_LCD) ? masterlist->lcd_backlight_state : masterlist->kb_backlight_state;
	if(which & G15_BACKLIGHT_LCD)
		masterlist->lcd_backlight_state = level;
	if(which & G15_BACKLIGHT_KB)
		masterlist->kb_backlight_state = level;
	/* while dark this just re-writes DARK - the new level is kept and
	 * takes effect on wake */
	apply_backlight(masterlist, which);
	pthread_mutex_unlock(&backlight_mutex);
	return prev;
}

void g15daemon_set_backlight_idle(g15daemon_t *masterlist, unsigned int dark, unsigned int wake_bright) {
	unsigned int changed;

	dark &= G15_BACKLIGHT_LCD|G15_BACKLIGHT_KB;
	pthread_mutex_lock(&backlight_mutex);
	changed = dark ^ masterlist->backlight_idle;
	/* remember the level that's actually lit, not the last 5s sync - the
	 * light key may have changed it just before */
	if(dark & ~masterlist->backlight_idle)
		read_backlight(masterlist);
	if(wake_bright) {
		if(changed & ~dark & G15_BACKLIGHT_LCD)
			masterlist->lcd_backlight_state = G15_BRIGHTNESS_BRIGHT;
		if(changed & ~dark & G15_BACKLIGHT_KB)
			masterlist->kb_backlight_state = G15_BRIGHTNESS_BRIGHT;
	}
	masterlist->backlight_idle = dark;
	apply_backlight(masterlist, changed);
	pthread_mutex_unlock(&backlight_mutex);
}

void g15daemon_sync_backlight(g15daemon_t *masterlist) {
	pthread_mutex_lock(&backlight_mutex);
	read_backlight(masterlist);
	pthread_mutex_unlock(&backlight_mutex);
}

void g15daemon_reapply_backlight(g15daemon_t *masterlist) {
	pthread_mutex_lock(&backlight_mutex);
	apply_backlight(masterlist, G15_BACKLIGHT_LCD|G15_BACKLIGHT_KB);
	pthread_mutex_unlock(&backlight_mutex);
}
