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

#include "keys.h"

/* a cycle key press shorter than this switches screens; a longer one
 * goes to the screen in front as a key press */
#define G15_CYCLE_TAP_MS 500

enum g15_keys_action g15daemon_keys_step(struct g15_keys *k, unsigned long keys,
					 unsigned long cycle_key, unsigned int now_ms) {
	enum g15_keys_action action;

	k->pressed = keys & ~k->held;
	if(!(keys & cycle_key) && !(k->held & cycle_key))
		action = G15_KEYS_FORWARD;
	else if(keys & cycle_key) {
		k->cycle_down_ms = now_ms;
		action = G15_KEYS_NONE;
	} else if(now_ms - k->cycle_down_ms < G15_CYCLE_TAP_MS)
		action = G15_KEYS_CYCLE;
	else
		action = G15_KEYS_HOLD;
	k->held = keys;
	return action;
}
