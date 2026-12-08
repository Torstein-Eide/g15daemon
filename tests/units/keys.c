/* Tests for keys.c through its interface. */

#include <stdio.h>
#include <string.h>
#include <libg15.h>
#include "keys.h"

static int failures;

#define CHECK(cond) do { \
	if(!(cond)) { \
		fprintf(stderr, "%s:%d: %s: CHECK(%s) failed\n", __FILE__, __LINE__, __func__, #cond); \
		failures++; \
	} \
} while(0)

#define CK G15_KEY_L1

static struct g15_keys k;

static void setup(void) {
	memset(&k, 0, sizeof(k));
}

static void test_other_keys_forward(void) {
	setup();
	CHECK(g15daemon_keys_step(&k, G15_KEY_G1, CK, 0) == G15_KEYS_FORWARD);
	CHECK(g15daemon_keys_step(&k, G15_KEY_G1|G15_KEY_L2, CK, 10) == G15_KEYS_FORWARD);
	CHECK(g15daemon_keys_step(&k, 0, CK, 20) == G15_KEYS_FORWARD);
}

static void test_tap_cycles(void) {
	setup();
	CHECK(g15daemon_keys_step(&k, CK, CK, 1000) == G15_KEYS_NONE);
	CHECK(g15daemon_keys_step(&k, 0, CK, 1499) == G15_KEYS_CYCLE);
}

static void test_hold_goes_to_screen(void) {
	setup();
	CHECK(g15daemon_keys_step(&k, CK, CK, 1000) == G15_KEYS_NONE);
	CHECK(g15daemon_keys_step(&k, 0, CK, 1500) == G15_KEYS_HOLD);
}

static void test_tap_across_clock_wrap(void) {
	setup();
	CHECK(g15daemon_keys_step(&k, CK, CK, 0xffffff00u) == G15_KEYS_NONE);
	CHECK(g15daemon_keys_step(&k, 0, CK, 0x10) == G15_KEYS_CYCLE);
}

static void test_mr_as_cycle_key(void) {
	setup();
	CHECK(g15daemon_keys_step(&k, G15_KEY_L1, G15_KEY_MR, 0) == G15_KEYS_FORWARD);
	CHECK(g15daemon_keys_step(&k, G15_KEY_L1|G15_KEY_MR, G15_KEY_MR, 10) == G15_KEYS_NONE);
	CHECK(g15daemon_keys_step(&k, G15_KEY_L1, G15_KEY_MR, 20) == G15_KEYS_CYCLE);
}

/* a key held down while another one changes is not pressed again */
static void test_pressed_is_the_edge(void) {
	setup();
	g15daemon_keys_step(&k, G15_KEY_L2, CK, 0);
	CHECK(k.pressed == G15_KEY_L2);
	g15daemon_keys_step(&k, G15_KEY_L2|G15_KEY_G1, CK, 10);
	CHECK(k.pressed == G15_KEY_G1);
	g15daemon_keys_step(&k, G15_KEY_L2, CK, 20);
	CHECK(k.pressed == 0);
	g15daemon_keys_step(&k, 0, CK, 30);
	CHECK(k.pressed == 0);
}

/* today's behaviour: while the cycle key is down, other key changes are
 * not forwarded, and each one restarts the tap timer */
static void test_keys_while_cycle_down(void) {
	setup();
	CHECK(g15daemon_keys_step(&k, CK, CK, 0) == G15_KEYS_NONE);
	CHECK(g15daemon_keys_step(&k, CK|G15_KEY_G1, CK, 400) == G15_KEYS_NONE);
	CHECK(g15daemon_keys_step(&k, G15_KEY_G1, CK, 800) == G15_KEYS_CYCLE);
	/* the release of a key pressed during the hold is forwarded */
	CHECK(g15daemon_keys_step(&k, 0, CK, 900) == G15_KEYS_FORWARD);
}

int main(void) {
	test_other_keys_forward();
	test_tap_cycles();
	test_hold_goes_to_screen();
	test_tap_across_clock_wrap();
	test_mr_as_cycle_key();
	test_pressed_is_the_edge();
	test_keys_while_cycle_down();
	if(failures)
		fprintf(stderr, "%d check(s) failed\n", failures);
	return failures ? 1 : 0;
}
