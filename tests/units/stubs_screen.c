/* Link-time stubs for screen.c. They record the redraw requests and LED
 * writes, and which locks were held at each. lcdlist_mutex is an
 * error-checking mutex here (see stub_screen_init()), so trylock from
 * the thread that holds it fails with EBUSY. */

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <libg15.h>
#include <g15daemon.h>
#include "stubs_screen.h"

pthread_mutex_t lcdlist_mutex;
pthread_mutex_t g15lib_mutex = PTHREAD_MUTEX_INITIALIZER;

int stub_nrefresh;
int stub_refresh_unlocked;
int stub_nleds;
unsigned int stub_leds;
int stub_leds_badlock;

/* 1 if the calling thread holds m, which must not be recursive */
static int held(pthread_mutex_t *m) {
	int ret = pthread_mutex_trylock(m);
	if(ret == 0) {
		if(pthread_mutex_unlock(m) != 0)
			abort();
		return 0;
	}
	if(ret != EBUSY)
		abort();
	return 1;
}

void stub_screen_init(void) {
	pthread_mutexattr_t attr;
	if(pthread_mutexattr_init(&attr) != 0 ||
	   pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK) != 0 ||
	   pthread_mutex_init(&lcdlist_mutex, &attr) != 0 ||
	   pthread_mutexattr_destroy(&attr) != 0) {
		fprintf(stderr, "stub_screen_init: mutex setup failed\n");
		abort();
	}
}

void stub_screen_reset(void) {
	stub_nrefresh = 0;
	stub_refresh_unlocked = 0;
	stub_nleds = 0;
	stub_leds = 0;
	stub_leds_badlock = 0;
}

void g15daemon_send_refresh(lcd_t *lcd) {
	(void)lcd;
	stub_nrefresh++;
	if(!held(&lcdlist_mutex))
		stub_refresh_unlocked++;
}

int setLEDs(unsigned int leds) {
	stub_nleds++;
	stub_leds = leds;
	if(held(&lcdlist_mutex) || !held(&g15lib_mutex))
		stub_leds_badlock++;
	return 0;
}
