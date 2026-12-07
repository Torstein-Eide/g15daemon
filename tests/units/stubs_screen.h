#ifndef G15DAEMON_STUBS_SCREEN_H
#define G15DAEMON_STUBS_SCREEN_H

extern int stub_nrefresh;
/* redraw requests made without lcdlist_mutex */
extern int stub_refresh_unlocked;
extern int stub_nleds;
extern unsigned int stub_leds;
/* LED writes made with lcdlist_mutex held or without g15lib_mutex */
extern int stub_leds_badlock;

/* make lcdlist_mutex an error-checking mutex; call once */
void stub_screen_init(void);
/* forget the recorded calls */
void stub_screen_reset(void);

#endif
