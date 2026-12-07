/* Tests for screen.c through its interface. */

#include <stdio.h>
#include <string.h>
#include <libg15.h>
#include <g15daemon.h>
#include "screen.h"
#include "stubs_screen.h"

static int failures;

#define CHECK(cond) do { \
	if(!(cond)) { \
		fprintf(stderr, "%s:%d: %s: CHECK(%s) failed\n", __FILE__, __LINE__, __func__, #cond); \
		failures++; \
	} \
} while(0)

static g15daemon_t list;
static lcd_t lcd;

static void setup(void) {
	memset(&list, 0, sizeof(list));
	memset(&lcd, 0, sizeof(lcd));
	lcd.masterlist = &list;
	lcd.connection = 7;
	stub_screen_reset();
}

static void test_update_redraws_only_on_change(void) {
	unsigned char frame[LCD_BUFSIZE];
	setup();
	memset(frame, 0x5a, sizeof(frame));
	g15daemon_screen_update(&lcd, frame, sizeof(frame));
	CHECK(memcmp(lcd.buf, frame, sizeof(frame)) == 0);
	CHECK(stub_nrefresh == 1);
	g15daemon_screen_update(&lcd, frame, sizeof(frame));
	CHECK(stub_nrefresh == 1);
	frame[100] = 0;
	g15daemon_screen_update(&lcd, frame, sizeof(frame));
	CHECK(lcd.buf[100] == 0);
	CHECK(stub_nrefresh == 2);
	CHECK(stub_refresh_unlocked == 0);
}

static void test_update_copies_only_len(void) {
	unsigned char frame[LCD_BUFSIZE];
	setup();
	memset(lcd.buf, 0x11, sizeof(lcd.buf));
	memset(frame, 0x22, sizeof(frame));
	g15daemon_screen_update(&lcd, frame, 10);
	CHECK(lcd.buf[9] == 0x22);
	CHECK(lcd.buf[10] == 0x11);
}

static void test_set_mkeys(void) {
	setup();
	lcd.state_changed = 0;
	g15daemon_screen_set_mkeys(&lcd, G15_LED_M1 | G15_LED_MR);
	CHECK(lcd.mkey_state == (G15_LED_M1 | G15_LED_MR));
	CHECK(lcd.state_changed);
	CHECK(stub_nleds == 0);
}

static void test_set_mkeys_key_handler_writes_leds(void) {
	setup();
	g15daemon_screen_set_keyhandler(&list, lcd.connection);
	g15daemon_screen_set_mkeys(&lcd, G15_LED_M2);
	CHECK(stub_nleds == 1);
	CHECK(stub_leds == G15_LED_M2);
	CHECK(stub_leds_badlock == 0);
}

static void test_set_contrast_returns_old(void) {
	setup();
	lcd.contrast_state = G15_CONTRAST_MEDIUM;
	lcd.state_changed = 0;
	CHECK(g15daemon_screen_set_contrast(&lcd, G15_CONTRAST_HIGH) == G15_CONTRAST_MEDIUM);
	CHECK(lcd.contrast_state == G15_CONTRAST_HIGH);
	CHECK(lcd.state_changed);
	CHECK(g15daemon_screen_set_contrast(&lcd, G15_CONTRAST_LOW) == G15_CONTRAST_HIGH);
}

static void test_keyhandler(void) {
	setup();
	g15daemon_screen_set_keyhandler(&list, 7);
	CHECK(list.remote_keyhandler_sock == 7);
	g15daemon_screen_clear_keyhandler(&list, 8);
	CHECK(list.remote_keyhandler_sock == 7);
	g15daemon_screen_clear_keyhandler(&list, 7);
	CHECK(list.remote_keyhandler_sock == 0);
}

int main(void) {
	stub_screen_init();
	test_update_redraws_only_on_change();
	test_update_copies_only_len();
	test_set_mkeys();
	test_set_mkeys_key_handler_writes_leds();
	test_set_contrast_returns_old();
	test_keyhandler();
	if(failures)
		fprintf(stderr, "%d check(s) failed\n", failures);
	return failures ? 1 : 0;
}
