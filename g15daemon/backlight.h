#ifndef G15DAEMON_BACKLIGHT_H
#define G15DAEMON_BACKLIGHT_H

/* The global LCD and keyboard backlight levels. Plugins use the
 * g15daemon_*backlight calls in g15daemon.h; this is for the daemon
 * itself. */

/* startup level of the light 'which' (G15_BACKLIGHT_LCD or _KB):
 * 'configured' (0-2) is written; -1 adopts the hardware's level */
unsigned int g15daemon_initial_backlight(int configured, unsigned int which);

#endif /* G15DAEMON_BACKLIGHT_H */
