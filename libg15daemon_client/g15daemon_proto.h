#ifndef G15DAEMON_PROTO_H
#define G15DAEMON_PROTO_H

/* The TCP protocol between g15daemon (plugins/g15_plugin_net.c) and its
 * clients (libg15daemon_client). Not installed: the command bytes that
 * clients need are G15DAEMON_* in g15daemon_client.h.
 *
 *   daemon -> client  G15PROTO_HELLO
 *   client -> daemon  4-byte buffer type, e.g. G15PROTO_BUF_PIXEL
 *   client -> daemon  frames of the buffer type's length, until close
 *   client -> daemon  1-byte commands as TCP urgent (MSG_OOB) data
 *   daemon -> client  1-byte answers as urgent data, for some commands */

#include "g15daemon_client.h"

#define G15PROTO_PORT 15550
#define G15PROTO_ADDR "127.0.0.1"
#define G15PROTO_HELLO "G15 daemon HELLO"

/* the daemon looks only at the first byte; 'T' is not supported */
#define G15PROTO_BUFTYPE_LEN 4
#define G15PROTO_BUF_PIXEL "GBUF"
#define G15PROTO_BUF_TEXT "TBUF"
#define G15PROTO_BUF_WBMP "WBUF"
#define G15PROTO_BUF_G15R "RBUF"

/* 'G': one byte per pixel, G15_WIDTH x G15_HEIGHT */
#define G15PROTO_FRAME_PIXEL G15_BUFSIZE
/* 'R': a libg15render canvas buffer (G15_BUFFER_LEN in libg15render.h) */
#define G15PROTO_FRAME_G15R 1048
/* 'W': a WBMP image read in steps of this size: a header of up to 5
 * bytes plus G15_WIDTH x G15_HEIGHT bits */
#define G15PROTO_FRAME_WBMP 865

enum g15proto_cmd {
	G15PROTO_CMD_NONE,
	G15PROTO_CMD_SWITCH_PRIORITIES,
	G15PROTO_CMD_NEVER_SELECT,
	G15PROTO_CMD_IS_FOREGROUND,
	G15PROTO_CMD_IS_USER_SELECTED,
	G15PROTO_CMD_MKEY_LIGHTS,
	G15PROTO_CMD_KEY_HANDLER,
	G15PROTO_CMD_BACKLIGHT,
	G15PROTO_CMD_KB_BACKLIGHT,
	G15PROTO_CMD_CONTRAST
};

/* What a command byte from a client asks for. The letter commands are
 * exact bytes. The others are G15DAEMON_<cmd> | value; *value is the
 * byte minus the command bit, 0 for the rest. A byte with several of
 * these bits is read as the first match in the order below. */
static inline enum g15proto_cmd g15proto_decode_cmd(unsigned char byte, unsigned char *value) {
	*value = 0;
	switch(byte) {
		case G15DAEMON_SWITCH_PRIORITIES:
			return G15PROTO_CMD_SWITCH_PRIORITIES;
		case G15DAEMON_NEVER_SELECT:
			return G15PROTO_CMD_NEVER_SELECT;
		case G15DAEMON_IS_FOREGROUND:
			return G15PROTO_CMD_IS_FOREGROUND;
		case G15DAEMON_IS_USER_SELECTED:
			return G15PROTO_CMD_IS_USER_SELECTED;
	}
	if(byte & G15DAEMON_MKEYLEDS) {
		*value = byte - G15DAEMON_MKEYLEDS;
		return G15PROTO_CMD_MKEY_LIGHTS;
	}
	if(byte & G15DAEMON_KEY_HANDLER)
		return G15PROTO_CMD_KEY_HANDLER;
	if(byte & G15DAEMON_BACKLIGHT) {
		*value = byte - G15DAEMON_BACKLIGHT;
		return G15PROTO_CMD_BACKLIGHT;
	}
	if(byte & G15DAEMON_KB_BACKLIGHT) {
		*value = byte - G15DAEMON_KB_BACKLIGHT;
		return G15PROTO_CMD_KB_BACKLIGHT;
	}
	if(byte & G15DAEMON_CONTRAST) {
		*value = byte - G15DAEMON_CONTRAST;
		return G15PROTO_CMD_CONTRAST;
	}
	return G15PROTO_CMD_NONE;
}

/* WBMP header at the start of a 'W' frame: type, fixheader, then width
 * and height as multi-byte integers (7 bits per byte, high bit = more).
 * Only a 2-byte width is read. Returns the header length. */
static inline unsigned int g15proto_wbmp_header(const unsigned char *buf, unsigned int *width, unsigned int *height) {
	if(buf[2] & 0x80) {
		*width = ((buf[2] & 0x7f) << 7) | buf[3];
		*height = buf[4];
		return 5;
	}
	*width = buf[2];
	*height = buf[3];
	return 4;
}

#endif /* G15DAEMON_PROTO_H */
