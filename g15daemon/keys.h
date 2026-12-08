#ifndef G15DAEMON_KEYS_H
#define G15DAEMON_KEYS_H

/* What a change in the held keys means: the tap-or-hold rule for the
 * cycle key. No I/O; the caller does the action. */

struct g15_keys {
	unsigned long held;		/* keys down at the last step */
	unsigned long pressed;		/* keys that went down at the last step */
	unsigned int cycle_down_ms;	/* when the cycle key went down */
};

enum g15_keys_action {
	G15_KEYS_NONE,		/* the cycle key is down: wait for its release */
	G15_KEYS_FORWARD,	/* send the keys to the plugins */
	G15_KEYS_CYCLE,		/* cycle key tapped: next screen */
	G15_KEYS_HOLD,		/* cycle key held: give it to the screen in front */
};

enum g15_keys_action g15daemon_keys_step(struct g15_keys *k, unsigned long keys,
					 unsigned long cycle_key, unsigned int now_ms);

#endif /* G15DAEMON_KEYS_H */
