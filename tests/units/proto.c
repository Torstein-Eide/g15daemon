/* Tests for g15daemon_proto.h: command decoding, the WBMP header and
 * the bytes on the wire. */

#include <stdio.h>
#include <string.h>
#include <libg15.h>
#include <libg15render.h>
#include "g15daemon_proto.h"

static int failures;

#define CHECK(cond) do { \
	if(!(cond)) { \
		fprintf(stderr, "%s:%d: %s: CHECK(%s) failed\n", __FILE__, __LINE__, __func__, #cond); \
		failures++; \
	} \
} while(0)

/* process_client_cmds() before g15proto_decode_cmd(), as it read a byte */
static enum g15proto_cmd old_decode(unsigned int byte, unsigned int *value) {
	*value = 0;
	switch(byte) {
		case 'p': return G15PROTO_CMD_SWITCH_PRIORITIES;
		case 'n': return G15PROTO_CMD_NEVER_SELECT;
		case 'v': return G15PROTO_CMD_IS_FOREGROUND;
		case 'u': return G15PROTO_CMD_IS_USER_SELECTED;
	}
	if(byte & 0x20) {
		*value = byte - 0x20;
		return G15PROTO_CMD_MKEY_LIGHTS;
	}
	else if(byte & 0x10)
		return G15PROTO_CMD_KEY_HANDLER;
	else if(byte & 0x80) {
		*value = byte - 0x80;
		return G15PROTO_CMD_BACKLIGHT;
	}
	else if(byte & 0x8) {
		*value = byte - 0x8;
		return G15PROTO_CMD_KB_BACKLIGHT;
	}
	else if(byte & 0x40) {
		*value = byte - 0x40;
		return G15PROTO_CMD_CONTRAST;
	}
	return G15PROTO_CMD_NONE;
}

static void test_decode_matches_old_code(void) {
	unsigned int byte, old_value;
	unsigned char value;
	for(byte = 0; byte < 256; byte++) {
		enum g15proto_cmd old = old_decode(byte, &old_value);
		CHECK(g15proto_decode_cmd(byte, &value) == old);
		CHECK(value == old_value);
	}
}

static void check_decode(unsigned char byte, enum g15proto_cmd cmd, unsigned char want) {
	unsigned char value;
	CHECK(g15proto_decode_cmd(byte, &value) == cmd);
	CHECK(value == want);
}

/* every byte g15_send_cmd() can send */
static void test_client_commands_decode(void) {
	unsigned char v;
	check_decode(G15DAEMON_SWITCH_PRIORITIES, G15PROTO_CMD_SWITCH_PRIORITIES, 0);
	check_decode(G15DAEMON_NEVER_SELECT, G15PROTO_CMD_NEVER_SELECT, 0);
	check_decode(G15DAEMON_IS_FOREGROUND, G15PROTO_CMD_IS_FOREGROUND, 0);
	check_decode(G15DAEMON_IS_USER_SELECTED, G15PROTO_CMD_IS_USER_SELECTED, 0);
	for(v = 0; v <= (G15_LED_M1|G15_LED_M2|G15_LED_M3|G15_LED_MR); v++)
		check_decode(G15DAEMON_MKEYLEDS | v, G15PROTO_CMD_MKEY_LIGHTS, v);
	for(v = 0; v <= G15_LED_MR; v++)
		check_decode(G15DAEMON_KEY_HANDLER | v, G15PROTO_CMD_KEY_HANDLER, 0);
	for(v = 0; v <= G15_CONTRAST_HIGH; v++)
		check_decode(G15DAEMON_CONTRAST | v, G15PROTO_CMD_CONTRAST, v);
	for(v = 0; v <= G15_BRIGHTNESS_BRIGHT; v++) {
		check_decode(G15DAEMON_BACKLIGHT | v, G15PROTO_CMD_BACKLIGHT, v);
		check_decode(G15DAEMON_KB_BACKLIGHT | v, G15PROTO_CMD_KB_BACKLIGHT, v);
	}
}

static void test_wire_constants(void) {
	CHECK(G15PROTO_PORT == 15550);
	CHECK(strlen(G15PROTO_HELLO) == 16);
	CHECK(strlen(G15PROTO_BUF_PIXEL) == G15PROTO_BUFTYPE_LEN);
	CHECK(G15PROTO_FRAME_PIXEL == G15_WIDTH * G15_HEIGHT);
	CHECK(G15PROTO_FRAME_G15R == G15_BUFFER_LEN);
	CHECK(G15PROTO_FRAME_WBMP == 5 + G15_WIDTH * G15_HEIGHT / 8);
}

static void test_wbmp_header(void) {
	unsigned int width, height;
	/* a one-byte width is below 128; 160 needs two bytes */
	const unsigned char short_hdr[] = { 0, 0, 100, 43 };
	const unsigned char long_hdr[] = { 0, 0, 0x81, 0x20, 43 };
	CHECK(g15proto_wbmp_header(short_hdr, &width, &height) == 4);
	CHECK(width == 100 && height == 43);
	CHECK(g15proto_wbmp_header(long_hdr, &width, &height) == 5);
	CHECK(width == 160 && height == 43);
}

int main(void) {
	test_decode_matches_old_code();
	test_client_commands_decode();
	test_wire_constants();
	test_wbmp_header();
	if(failures)
		fprintf(stderr, "%d check(s) failed\n", failures);
	return failures ? 1 : 0;
}
