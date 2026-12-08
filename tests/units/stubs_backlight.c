/* Link-time stubs for backlight.c: libg15's brightness calls on a stub
 * keyboard. g15lib_mutex is an error-checking mutex here (see
 * stub_backlight_init()), so trylock from the thread that holds it
 * fails with EBUSY. */

#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <libg15.h>
#include <g15daemon.h>
#include "stubs_backlight.h"

pthread_mutex_t g15lib_mutex;

unsigned int stub_lcd, stub_kb;
int stub_nset_lcd, stub_nset_kb;
int stub_set_unlocked;
int stub_get_error;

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

void stub_backlight_init(void) {
	pthread_mutexattr_t attr;
	if(pthread_mutexattr_init(&attr) != 0 ||
	   pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK) != 0 ||
	   pthread_mutex_init(&g15lib_mutex, &attr) != 0 ||
	   pthread_mutexattr_destroy(&attr) != 0)
		abort();
}

void stub_backlight_reset(unsigned int lcd, unsigned int kb) {
	stub_lcd = lcd;
	stub_kb = kb;
	stub_nset_lcd = stub_nset_kb = 0;
	stub_set_unlocked = 0;
	stub_get_error = 0;
}

int setLCDBrightness(unsigned int level) {
	if(!held(&g15lib_mutex))
		stub_set_unlocked++;
	stub_nset_lcd++;
	stub_lcd = level;
	return G15_NO_ERROR;
}

int setKBBrightness(unsigned int level) {
	if(!held(&g15lib_mutex))
		stub_set_unlocked++;
	stub_nset_kb++;
	stub_kb = level;
	return G15_NO_ERROR;
}

int getLCDBrightness(unsigned int *level) {
	if(stub_get_error)
		return stub_get_error;
	*level = stub_lcd;
	return G15_NO_ERROR;
}

int getKBBrightness(unsigned int *level) {
	if(stub_get_error)
		return stub_get_error;
	*level = stub_kb;
	return G15_NO_ERROR;
}

int g15daemon_log(int priority, const char *fmt, ...) {
	va_list ap;
	if(priority > LOG_WARNING)
		return 0;
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	return 0;
}
