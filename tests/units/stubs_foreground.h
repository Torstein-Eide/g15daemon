#ifndef G15DAEMON_STUBS_FOREGROUND_H
#define G15DAEMON_STUBS_FOREGROUND_H

#define STUB_CFG_MAX 32
#define STUB_EVENTS_MAX 64

struct stub_event {
	void *caller;
	unsigned int event;
	unsigned long value;
};

extern struct stub_event stub_events[STUB_EVENTS_MAX];
extern int stub_nevents;
extern int stub_nrefresh;

/* forget the config, the events and the redraw count */
void stub_reset(void);
/* value of key in [Screen Priority], or NULL */
const char *stub_cfg(const char *key);

#endif
