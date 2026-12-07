#ifndef G15DAEMON_SCREEN_H
#define G15DAEMON_SCREEN_H

#include <g15daemon.h>

/* A screen's frame and display state (lcd_t.buf, contrast_state,
 * mkey_state, state_changed) and the key handler client. Each function
 * takes the locks it needs itself; lcdlist_mutex is recursive, so a
 * caller may already hold it. */

/* copy len (at most LCD_BUFSIZE) bytes of a packed frame into lcd->buf
 * and ask for a redraw, only if they differ from what is there */
void g15daemon_screen_update(lcd_t *lcd, const unsigned char *buf, unsigned int len);
/* the M-key LEDs this screen wants when it is in front; written to the
 * keyboard at once if the screen's client is the key handler */
void g15daemon_screen_set_mkeys(lcd_t *lcd, unsigned int mkeys);
/* the contrast this screen wants when it is in front; returns the
 * previous one */
unsigned char g15daemon_screen_set_contrast(lcd_t *lcd, unsigned int contrast);

#endif /* G15DAEMON_SCREEN_H */
