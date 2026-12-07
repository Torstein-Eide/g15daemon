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

#endif /* G15DAEMON_PROTO_H */
