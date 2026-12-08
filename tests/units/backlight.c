/* Tests for backlight.c through its interface, on a stub keyboard. */

#include <stdio.h>
#include <string.h>
#include <libg15.h>
#include <g15daemon.h>
#include "backlight.h"
#include "stubs_backlight.h"

static int failures;

#define CHECK(cond) do { \
	if(!(cond)) { \
		fprintf(stderr, "%s:%d: %s: CHECK(%s) failed\n", __FILE__, __LINE__, __func__, #cond); \
		failures++; \
	} \
} while(0)

#define LCD G15_BACKLIGHT_LCD
#define KB G15_BACKLIGHT_KB
#define DARK G15_BRIGHTNESS_DARK
#define MEDIUM G15_BRIGHTNESS_MEDIUM
#define BRIGHT G15_BRIGHTNESS_BRIGHT

static g15daemon_t list;

/* daemon and keyboard agree on lcd and kb */
static void setup(unsigned int lcd, unsigned int kb) {
	memset(&list, 0, sizeof(list));
	list.lcd_backlight_state = lcd;
	list.kb_backlight_state = kb;
	stub_backlight_reset(lcd, kb);
}

static void test_initial_configured_is_written(void) {
	setup(DARK, DARK);
	CHECK(g15daemon_initial_backlight(BRIGHT, LCD) == BRIGHT);
	CHECK(stub_lcd == BRIGHT && stub_nset_lcd == 1 && stub_nset_kb == 0);
	CHECK(g15daemon_initial_backlight(MEDIUM, KB) == MEDIUM);
	CHECK(stub_kb == MEDIUM && stub_nset_kb == 1);
}

static void test_initial_unset_adopts_hardware(void) {
	setup(DARK, BRIGHT);
	CHECK(g15daemon_initial_backlight(-1, LCD) == DARK);
	CHECK(g15daemon_initial_backlight(-1, KB) == BRIGHT);
	CHECK(stub_nset_lcd == 0 && stub_nset_kb == 0);
	stub_lcd = 7;
	CHECK(g15daemon_initial_backlight(-1, LCD) == BRIGHT);
	stub_get_error = G15_ERROR_UNSUPPORTED;
	CHECK(g15daemon_initial_backlight(-1, LCD) == MEDIUM);
}

static void test_set_writes_one_light(void) {
	setup(MEDIUM, MEDIUM);
	CHECK(g15daemon_set_backlight(&list, LCD, BRIGHT) == MEDIUM);
	CHECK(list.lcd_backlight_state == BRIGHT && stub_lcd == BRIGHT);
	CHECK(stub_nset_lcd == 1 && stub_nset_kb == 0);
	CHECK(g15daemon_set_backlight(&list, KB, 9) == MEDIUM);
	CHECK(list.kb_backlight_state == BRIGHT && stub_kb == BRIGHT);
	CHECK(stub_nset_lcd == 1 && stub_nset_kb == 1);
	CHECK(stub_set_unlocked == 0);
}

static void test_set_while_idle_waits_for_wake(void) {
	setup(MEDIUM, MEDIUM);
	g15daemon_set_backlight_idle(&list, LCD, 0);
	CHECK(stub_lcd == DARK);
	g15daemon_set_backlight(&list, LCD, BRIGHT);
	CHECK(stub_lcd == DARK && list.lcd_backlight_state == BRIGHT);
	g15daemon_set_backlight_idle(&list, 0, 0);
	CHECK(stub_lcd == BRIGHT);
}

static void test_idle_writes_only_changed_lights(void) {
	setup(MEDIUM, MEDIUM);
	g15daemon_set_backlight_idle(&list, LCD, 0);
	CHECK(stub_nset_lcd == 1 && stub_nset_kb == 0);
	g15daemon_set_backlight_idle(&list, LCD, 0);
	CHECK(stub_nset_lcd == 1);
	g15daemon_set_backlight_idle(&list, 0, 0);
	CHECK(stub_lcd == MEDIUM && stub_nset_lcd == 2 && stub_nset_kb == 0);
	CHECK(stub_kb == MEDIUM);
	CHECK(stub_set_unlocked == 0);
}

/* a level changed outside g15daemon just before idle is the one restored */
static void test_idle_reads_level_before_dark(void) {
	setup(MEDIUM, MEDIUM);
	stub_lcd = BRIGHT;
	g15daemon_set_backlight_idle(&list, LCD, 0);
	g15daemon_set_backlight_idle(&list, 0, 0);
	CHECK(stub_lcd == BRIGHT);
}

static void test_wake_bright(void) {
	setup(DARK, MEDIUM);
	g15daemon_set_backlight_idle(&list, LCD, 0);
	g15daemon_set_backlight_idle(&list, 0, 1);
	CHECK(stub_lcd == BRIGHT && list.lcd_backlight_state == BRIGHT);
	CHECK(list.kb_backlight_state == MEDIUM && stub_nset_kb == 0);
}

static void test_sync_adopts_outside_changes(void) {
	setup(MEDIUM, MEDIUM);
	stub_lcd = DARK;
	stub_kb = BRIGHT;
	g15daemon_sync_backlight(&list);
	CHECK(list.lcd_backlight_state == DARK && list.kb_backlight_state == BRIGHT);
	CHECK(stub_nset_lcd == 0 && stub_nset_kb == 0);
}

static void test_sync_keeps_level_when_unreadable(void) {
	setup(MEDIUM, MEDIUM);
	stub_lcd = 7;
	stub_kb = DARK;
	stub_get_error = G15_ERROR_UNSUPPORTED;
	g15daemon_sync_backlight(&list);
	CHECK(list.lcd_backlight_state == MEDIUM && list.kb_backlight_state == MEDIUM);
	stub_get_error = 0;
	g15daemon_sync_backlight(&list);
	CHECK(list.lcd_backlight_state == MEDIUM && list.kb_backlight_state == DARK);
}

/* a light forced dark reads DARK; that is not the user's level */
static void test_sync_skips_dark_light(void) {
	setup(MEDIUM, MEDIUM);
	g15daemon_set_backlight_idle(&list, LCD, 0);
	stub_kb = BRIGHT;
	g15daemon_sync_backlight(&list);
	CHECK(list.lcd_backlight_state == MEDIUM && list.kb_backlight_state == BRIGHT);
}

static void test_reapply_writes_both(void) {
	setup(BRIGHT, MEDIUM);
	g15daemon_set_backlight_idle(&list, KB, 0);
	stub_backlight_reset(DARK, BRIGHT);
	g15daemon_reapply_backlight(&list);
	CHECK(stub_lcd == BRIGHT && stub_kb == DARK);
	CHECK(stub_nset_lcd == 1 && stub_nset_kb == 1);
	CHECK(stub_set_unlocked == 0);
}

int main(void) {
	stub_backlight_init();
	test_initial_configured_is_written();
	test_initial_unset_adopts_hardware();
	test_set_writes_one_light();
	test_set_while_idle_waits_for_wake();
	test_idle_writes_only_changed_lights();
	test_idle_reads_level_before_dark();
	test_wake_bright();
	test_sync_adopts_outside_changes();
	test_sync_keeps_level_when_unreadable();
	test_sync_skips_dark_light();
	test_reapply_writes_both();
	if(failures)
		fprintf(stderr, "%d check(s) failed\n", failures);
	return failures ? 1 : 0;
}
