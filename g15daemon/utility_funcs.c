/*
 * This file is part of g15daemon.
 *
 * g15daemon is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * g15daemon is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with g15daemon; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * (c) 2006-2021 Mike Lampard, Philip Lawatsch, Daniel Menelkir and others
 *
 * This daemon listens on localhost port 15550 for client connections,
 * and arbitrates LCD display.  Allows for multiple simultaneous clients.
 * Client screens can be cycled through by pressing the 'L1' key.
 */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <poll.h>
#include <ctype.h>
#include <sys/time.h>
#ifdef HAVE_CONFIG_H
	#include <config.h>
#endif
#include "g15daemon.h"
#include <libg15.h>
#include <stdarg.h>
#include <limits.h>
#include <libg15render.h>

extern unsigned int g15daemon_debug;
extern volatile int leaving;
#define G15DAEMON_PIDFILE "/var/run/g15daemon.pid"


/* if no exitfunc or eventhandler, member should be NULL */
const plugin_info_t generic_info[] = {
	/* TYPE, name, initfunc, updatefreq, exitfunc, eventhandler */
	{G15_PLUGIN_LCD_CLIENT, "BackwardCompatible", NULL, 0, NULL, (void*)internal_generic_eventhandler},
	{G15_PLUGIN_NONE,        ""          , NULL,     0,   NULL, NULL}
};

/* handy function from xine_utils.c */
void *g15daemon_xmalloc(size_t size) {
	void *ptr;
	/* prevent xmalloc(0) of possibly returning NULL */
	if( !size )
		size++;
	if((ptr = calloc(1, size)) == NULL) {
		g15daemon_log(LOG_CRIT, "g15_xmalloc() failed: %s.\n", strerror(errno));
		return NULL;
	}
	return ptr;
}

/* LCD redraw requests from clients to the draw thread. refresh_pending is
 * a flag, not a count: several updates between two draws are coalesced
 * into one draw of the latest buffer. Used to be an unlocked int with a
 * throwaway local mutex on the condvar, which raced and lost wakeups. */
static pthread_mutex_t refresh_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t lcd_refresh;
static int refresh_pending=0;

void g15daemon_init_refresh() {
	/* monotonic, so the 1s timeout in g15daemon_wait_refresh() isn't
	 * thrown off by wall-clock changes */
	pthread_condattr_t attr;
	pthread_condattr_init(&attr);
	pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
	pthread_cond_init(&lcd_refresh, &attr);
	pthread_condattr_destroy(&attr);
}

void g15daemon_send_refresh(lcd_t *lcd) {
	int wanted;
	pthread_mutex_lock(&lcdlist_mutex);	/* recursive - callers may hold it */
	wanted = (lcd==lcd->masterlist->current->lcd||lcd->state_changed);
	pthread_mutex_unlock(&lcdlist_mutex);
	if(wanted) {
		pthread_mutex_lock(&refresh_mutex);
		refresh_pending = 1;
		pthread_cond_signal(&lcd_refresh);
		pthread_mutex_unlock(&refresh_mutex);
	}
}

/* returns 1 when a client asked for a redraw, 0 after 1s without one (or
 * when leaving) - the draw thread uses the timeout as its clock for the
 * watchdog and status updates */
int g15daemon_wait_refresh() {
	struct timespec timeout;
	int got;
	clock_gettime(CLOCK_MONOTONIC, &timeout);
	timeout.tv_sec += 1;
	pthread_mutex_lock(&refresh_mutex);
	while(!refresh_pending && !leaving) {
		if(pthread_cond_timedwait(&lcd_refresh, &refresh_mutex, &timeout) == ETIMEDOUT)
			break;
	}
	got = refresh_pending;
	refresh_pending = 0;
	pthread_mutex_unlock(&refresh_mutex);
	return got;
}

void g15daemon_quit_refresh() {
	pthread_cond_destroy(&lcd_refresh);
}

/* whether pid looks like a g15daemon - after a crash or SIGKILL the stale
 * pidfile's pid may belong to an unrelated process by now, and the daemon
 * would refuse to start ("already running", exit 0). Where /proc isn't
 * available, any live process counts. */
static int uf_pid_is_g15daemon(int pid) {
	char path[64], comm[64];
	FILE *f;
	int is = 1;
	snprintf(path, sizeof(path), "/proc/%d/comm", pid);
	if((f = fopen(path, "r")) != NULL) {
		if(fgets(comm, sizeof(comm), f))
			is = strncmp(comm, "g15daemon", 9) == 0;
		fclose(f);
	}
	return is;
}

int uf_return_running(){
	int fd;
	char pidtxt[128];
	int pid;
	int l;
	if ((fd = open(G15DAEMON_PIDFILE, O_RDONLY)) < 0) {
		return -1;
	}
	l = read(fd,pidtxt,sizeof(pidtxt)-1);
	close(fd);
	if(l < 0) {
		unlink (G15DAEMON_PIDFILE);
		return -1;
	}
	pidtxt[l] = '\0';
	if((pid = atoi(pidtxt)) <= 0) {
		g15daemon_log(LOG_WARNING,"pidfile corrupt - removing it");
		unlink(G15DAEMON_PIDFILE);
		return -1;
	}
	if(((kill(pid,0) != 0) && errno != EPERM) || !uf_pid_is_g15daemon(pid)) {
		g15daemon_log(LOG_WARNING,"Process died - removing pidfile");
		unlink(G15DAEMON_PIDFILE);
		return -1;
	}
	return pid;
}

int uf_create_pidfile() {
	char pidtxt[128];
	size_t l;
	int fd;
	/* clears a stale pidfile; main() has already refused to start if a
	 * live g15daemon owns it */
	uf_return_running();
	if ((fd = open(G15DAEMON_PIDFILE, O_CREAT|O_RDWR|O_EXCL, 0644)) < 0) {
		g15daemon_log(LOG_ERR, "Unable to create %s: %s", G15DAEMON_PIDFILE, strerror(errno));
		return 1;
	}
	snprintf(pidtxt, sizeof(pidtxt), "%lu\n", (unsigned long) getpid());
	l = strlen(pidtxt);
	if ((size_t)write(fd, pidtxt, l) != l) {
		g15daemon_log(LOG_WARNING, "write(): %s", strerror(errno));
		unlink(G15DAEMON_PIDFILE);
	}
	close(fd);
	return 0;
}

/* syslog wrapper */
/* Standard syslog severities (LOG_EMERG 0 ... LOG_DEBUG 7). Messages up
 * to the verbosity threshold are emitted, the rest dropped:
 *   no -d      LOG_NOTICE  -> syslog/journal
 *   -d / -d 1  LOG_NOTICE  -> stderr
 *   -d 2       LOG_INFO    -> stderr
 *   -d 3+      LOG_DEBUG   -> stderr
 * On stderr each line gets the level: as a "<N>" prefix when stderr is
 * connected to the journal ($JOURNAL_STREAM, which journald parses into
 * the record's priority), else as a readable "notice: " label. */
int g15daemon_log (int priority, const char *fmt, ...) {
	static const char *const names[] = {
		"emerg", "alert", "crit", "err", "warning", "notice", "info", "debug"
	};
	va_list argp;
	int threshold;
	int level = LOG_PRI(priority);

	switch(g15daemon_debug) {
		case 0:
		case 1:
			threshold = LOG_NOTICE;
			break;
		case 2:
			threshold = LOG_INFO;
			break;
		default:
			threshold = LOG_DEBUG;
	}
	if(level > threshold)
		return 0;

	va_start (argp, fmt);
	if(g15daemon_debug == 0) {
		vsyslog(priority, fmt, argp);
	}
	else {
		char msg[1024];
		size_t len;

		vsnprintf(msg, sizeof(msg), fmt, argp);
		/* many callers end their format with "\n" - don't double it */
		len = strlen(msg);
		while(len && msg[len-1] == '\n')
			msg[--len] = '\0';
		if(getenv("JOURNAL_STREAM"))
			fprintf(stderr, "<%d>%s\n", level, msg);
		else
			fprintf(stderr, "%s: %s\n", names[level], msg);
	}
	va_end (argp);
	return 0;
}

/* takes a 6880 byte (1byte==1pixel) buffer and packs it into libg15 format. */
void g15daemon_convert_buf(lcd_t *lcd, unsigned char * orig_buf) {
	unsigned int x,y,val;
	for(x=0;x<160;x++)
	for(y=0;y<43;y++){
		unsigned int pixel_offset = y * LCD_WIDTH + x;
		unsigned int byte_offset = pixel_offset / 8;
		unsigned int bit_offset = 7-(pixel_offset % 8);
		val = orig_buf[x+(y*160)];
		if (val)
			lcd->buf[byte_offset] = lcd->buf[byte_offset] | 1 << bit_offset;
		else
			lcd->buf[byte_offset] = lcd->buf[byte_offset]  &  ~(1 << bit_offset);
	}
}

/* wrap the libg15 functions */
int uf_write_buf_to_g15(lcd_t *lcd){
	int retval = 0;
	#ifdef LIBUSB_BLOCKS
		retval = writePixmapToLCD(lcd->buf);
	#else
	pthread_mutex_lock(&g15lib_mutex);
	retval = writePixmapToLCD(lcd->buf);
	pthread_mutex_unlock(&g15lib_mutex);
	#endif
	return retval;
}

int uf_read_keypresses(unsigned int *keypresses, unsigned int timeout){
	int retval=0;
	#ifdef LIBUSB_BLOCKS
		retval = getPressedKeys(keypresses, timeout);
	#else
		/* Uses g15keys_mutex, not g15lib_mutex: this call blocks for up to
		 * `timeout` inside poll() while holding its lock, and is called in a
		 * near-continuous retry loop by keyboard_watch_thread whenever idle.
		 * Sharing g15lib_mutex with LCD/LED writes let that starve them for
		 * seconds. Keys (evdev) and LCD/LED (fbdev/sysfs) are independent
		 * kernel devices now, so no serialization is needed between them. */
		pthread_mutex_lock(&g15keys_mutex);
		retval = getPressedKeys(keypresses, timeout);
		pthread_mutex_unlock(&g15keys_mutex);
	#endif
	return retval;
}

/* Send one key state to a client without blocking (the caller holds
 * lcdlist_mutex). A client that isn't reading misses the key - logged at
 * debug only, a display-only client never reads. Only whole values are
 * sent: a partial write would misalign every later value the client
 * reads, so the connection is shut down instead and its thread ends. */
void g15daemon_send_key(int sock, unsigned long value) {
	struct pollfd pfd;
	ssize_t n;

	pfd.fd = sock;
	pfd.events = POLLOUT;
	pfd.revents = 0;
	if(poll(&pfd, 1, 0) != 1 || !(pfd.revents & POLLOUT)) {
		g15daemon_log(LOG_DEBUG, "Client fd %d not reading - key dropped", sock);
		return;
	}
	n = send(sock, &value, sizeof(value), MSG_DONTWAIT);
	if(n == (ssize_t)sizeof(value))
		return;
	if(n > 0) {
		g15daemon_log(LOG_WARNING, "Partial key write to client fd %d - disconnecting it", sock);
		shutdown(sock, SHUT_RDWR);
	}
	else
		g15daemon_log(LOG_DEBUG, "Key send to client fd %d failed: %s", sock, strerror(errno));
}

/* Sleep routine (hackish). */
void g15daemon_sleep(int seconds) {
	pthread_mutex_t dummy_mutex;
	static pthread_cond_t dummy_cond = PTHREAD_COND_INITIALIZER;
	struct timespec timeout;
	/* Create a dummy mutex which doesn't unlock for sure while waiting. */
	pthread_mutex_init(&dummy_mutex, NULL);
	pthread_mutex_lock(&dummy_mutex);
	timeout.tv_sec = time(NULL) + seconds;
	timeout.tv_nsec = 0;
	pthread_cond_timedwait(&dummy_cond, &dummy_mutex, &timeout);
	/*    pthread_cond_destroy(&dummy_cond); */
	pthread_mutex_unlock(&dummy_mutex);
	pthread_mutex_destroy(&dummy_mutex);
}

/* microsecond sleep routine. */
int g15daemon_usleep(int useconds) {
	struct timeval timeout;
	if(useconds < 10000)
		useconds = 10000;
	timeout.tv_sec = useconds / 1000000;
	timeout.tv_usec = useconds % 1000000;
	return select (0,0,0,0,&timeout);
}

/* millisecond sleep routine. */
int g15daemon_msleep(int milliseconds) {
	return g15daemon_usleep(milliseconds*1000);
}
/* monotonic: only used for intervals (the L1 tap-vs-hold timing), which a
 * wall-clock change used to throw off */
unsigned int g15daemon_gettime_ms(){
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned int)(ts.tv_sec*1000 + ts.tv_nsec/1000000);
}

/* generic event handler used unless overridden (only loading a plugin will override currently)*/
int internal_generic_eventhandler(plugin_event_t *event) {
	lcd_t *lcd = (lcd_t*) event->lcd;
	switch (event->event){
		case G15_EVENT_KEYPRESS: {
			if(lcd->g15plugin->plugin_handle){ /* loadable plugin */
				/* plugin had null for eventhandler therefore doesnt want events.. throw them away */
			}
		}
		break;
		case G15_EVENT_VISIBILITY_CHANGED:
			break;
		default:
			break;
	}
	return G15_PLUGIN_OK;
}

/* Serializes backlight state changes from the net plugin's client threads,
 * the keyboard thread and the logind plugin, so a state update and its
 * hardware write can't interleave with another one. Taken before
 * g15lib_mutex, never while holding it. */
static pthread_mutex_t backlight_mutex = PTHREAD_MUTEX_INITIALIZER;

/* push the lights in the G15_BACKLIGHT_* mask 'which' to the hardware -
 * only those, so a light g15daemon isn't changing (the keyboard one, which
 * UPower/GNOME manage on idle) isn't rewritten under another program.
 * backlight_mutex must be held */
static void apply_backlight(g15daemon_t *masterlist, unsigned int which) {
	unsigned int lcd_level = (masterlist->backlight_idle & G15_BACKLIGHT_LCD) ?
		G15_BRIGHTNESS_DARK : masterlist->lcd_backlight_state;
	unsigned int kb_level = (masterlist->backlight_idle & G15_BACKLIGHT_KB) ?
		G15_BRIGHTNESS_DARK : masterlist->kb_backlight_state;

	pthread_mutex_lock(&g15lib_mutex);
	if(which & G15_BACKLIGHT_LCD)
		setLCDBrightness(lcd_level);
#if LIBG15_VERSION >= 1200
	if(which & G15_BACKLIGHT_KB)
		setKBBrightness(kb_level);
#endif
	pthread_mutex_unlock(&g15lib_mutex);
}

/* Adopt levels changed outside g15daemon - the kernel driver handles the
 * light key itself, and UPower/desktop power managers may claim
 * g15::kbd_backlight - so the status line shows the real levels and
 * waking from idle restores what the user actually set. Skipped for a
 * light forced dark on purpose. backlight_mutex must be held. */
static void read_backlight(g15daemon_t *masterlist) {
#if LIBG15_VERSION >= 1202
	unsigned int lcd = masterlist->lcd_backlight_state;
	unsigned int kb = masterlist->kb_backlight_state;

	if((masterlist->backlight_idle & (G15_BACKLIGHT_LCD|G15_BACKLIGHT_KB)) ==
	   (G15_BACKLIGHT_LCD|G15_BACKLIGHT_KB))
		return;
	pthread_mutex_lock(&g15lib_mutex);
	if((masterlist->backlight_idle & G15_BACKLIGHT_LCD) ||
	   getLCDBrightness(&lcd) != G15_NO_ERROR || lcd > G15_BRIGHTNESS_BRIGHT)
		lcd = masterlist->lcd_backlight_state;
	if((masterlist->backlight_idle & G15_BACKLIGHT_KB) ||
	   getKBBrightness(&kb) != G15_NO_ERROR || kb > G15_BRIGHTNESS_BRIGHT)
		kb = masterlist->kb_backlight_state;
	pthread_mutex_unlock(&g15lib_mutex);
	if(lcd != masterlist->lcd_backlight_state || kb != masterlist->kb_backlight_state) {
		g15daemon_log(LOG_INFO, "Backlight changed outside g15daemon: LCD %u -> %u, keyboard %u -> %u",
			      masterlist->lcd_backlight_state, lcd, masterlist->kb_backlight_state, kb);
		masterlist->lcd_backlight_state = lcd;
		masterlist->kb_backlight_state = kb;
	}
#else
	(void)masterlist;
#endif
}

unsigned int g15daemon_set_backlight(g15daemon_t *masterlist, unsigned int which, unsigned int level) {
	unsigned int prev;

	if(level > G15_BRIGHTNESS_BRIGHT)
		level = G15_BRIGHTNESS_BRIGHT;

	pthread_mutex_lock(&backlight_mutex);
	prev = (which & G15_BACKLIGHT_LCD) ? masterlist->lcd_backlight_state : masterlist->kb_backlight_state;
	if(which & G15_BACKLIGHT_LCD)
		masterlist->lcd_backlight_state = level;
	if(which & G15_BACKLIGHT_KB)
		masterlist->kb_backlight_state = level;
	/* while dark this just re-writes DARK - the new level is kept and
	 * takes effect on wake */
	apply_backlight(masterlist, which);
	pthread_mutex_unlock(&backlight_mutex);
	return prev;
}

void g15daemon_set_backlight_idle(g15daemon_t *masterlist, unsigned int dark, unsigned int wake_bright) {
	unsigned int changed;

	dark &= G15_BACKLIGHT_LCD|G15_BACKLIGHT_KB;
	pthread_mutex_lock(&backlight_mutex);
	changed = dark ^ masterlist->backlight_idle;
	/* remember the level that's actually lit, not the last 5s sync - the
	 * light key may have changed it just before */
	if(dark & ~masterlist->backlight_idle)
		read_backlight(masterlist);
	if(wake_bright) {
		if(changed & ~dark & G15_BACKLIGHT_LCD)
			masterlist->lcd_backlight_state = G15_BRIGHTNESS_BRIGHT;
		if(changed & ~dark & G15_BACKLIGHT_KB)
			masterlist->kb_backlight_state = G15_BRIGHTNESS_BRIGHT;
	}
	masterlist->backlight_idle = dark;
	apply_backlight(masterlist, changed);
	pthread_mutex_unlock(&backlight_mutex);
}

void g15daemon_sync_backlight(g15daemon_t *masterlist) {
	pthread_mutex_lock(&backlight_mutex);
	read_backlight(masterlist);
	pthread_mutex_unlock(&backlight_mutex);
}

void g15daemon_reapply_backlight(g15daemon_t *masterlist) {
	pthread_mutex_lock(&backlight_mutex);
	apply_backlight(masterlist, G15_BACKLIGHT_LCD|G15_BACKLIGHT_KB);
	pthread_mutex_unlock(&backlight_mutex);
}

int uf_screendump_pbm(unsigned char *buffer,char *filename) {
	FILE *f;
	int x,y;
	#define WIDTH 40
	g15canvas *canvas=g15daemon_xmalloc(sizeof(g15canvas));
	memcpy(canvas->buffer,buffer,LCD_BUFSIZE);
	f = fopen(filename,"w+");
	fprintf(f,"P1\n160 43\n");
	fprintf(f,"# G15 screendump - %s\n\n",filename);
	for(y=0;y<43;y++)
		for(x=0;x<160;x++) {
			fprintf(f,"%i",g15r_getPixel(canvas,x,y));
			if(x%WIDTH==WIDTH-1)
			fprintf(f,"\n");
		}
	fclose(f);
	free(canvas);
	return 0;
}
