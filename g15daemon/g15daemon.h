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
#ifndef G15DAEMON
#define G15DAEMON

#ifndef BLACKnWHITE
	#define BLACK 1
	#define WHITE 0
	#define BLACKnWHITE
#endif

#define LCD_WIDTH 160
#define LCD_HEIGHT 43
#define LCD_BUFSIZE 1048

#ifdef HAVE_CONFIG_H
	#include <config.h>
#endif

#include <pthread.h>
#include <pwd.h>
#include <sys/types.h>
#include <syslog.h>
#include <time.h>
#include <g15daemon_client.h>

/* Reusable millisecond timing pair, e.g.:
 *   struct g15_timer t; g15_timer_start(&t); ...; double ms = g15_timer_ms(&t);
 * Used to instrument how long individual phases of the daemon take (startup
 * phases, LCD draw time) - see main.c. Formalizes the ad-hoc gettimeofday()
 * instrumentation used to track down a mutex-starvation bug into something
 * permanent rather than one-off debug scaffolding that has to be re-added
 * every time. */
struct g15_timer {
	struct timespec t0;
};

static inline void g15_timer_start(struct g15_timer *t) {
	clock_gettime(CLOCK_MONOTONIC, &t->t0);
}

static inline double g15_timer_ms(struct g15_timer *t) {
	struct timespec t1;
	clock_gettime(CLOCK_MONOTONIC, &t1);
	return (t1.tv_sec - t->t0.tv_sec) * 1000.0 + (t1.tv_nsec - t->t0.tv_nsec) / 1e6;
}

/* the daemon's names for the client commands in g15daemon_client.h */
#define CLIENT_CMD_GET_KEYSTATE G15DAEMON_GET_KEYSTATE
#define CLIENT_CMD_SWITCH_PRIORITIES G15DAEMON_SWITCH_PRIORITIES
#define CLIENT_CMD_NEVER_SELECT G15DAEMON_NEVER_SELECT
#define CLIENT_CMD_IS_FOREGROUND G15DAEMON_IS_FOREGROUND
#define CLIENT_CMD_IS_USER_SELECTED G15DAEMON_IS_USER_SELECTED
#define CLIENT_CMD_BACKLIGHT G15DAEMON_BACKLIGHT
#define CLIENT_CMD_KB_BACKLIGHT G15DAEMON_KB_BACKLIGHT
#define CLIENT_CMD_CONTRAST G15DAEMON_CONTRAST
#define CLIENT_CMD_MKEY_LIGHTS G15DAEMON_MKEYLEDS
/* if the following CMD is sent from a client, G15Daemon will not send any MR or G? keypresses via uinput,
 * all M&G keys must be handled by the client.  If the client dies or exits, normal functions resume. */
#define CLIENT_CMD_KEY_HANDLER G15DAEMON_KEY_HANDLER

enum {
	/* plugin types - LCD plugins are provided with a lcd_t and keystates via EVENT when visible.
	CORE plugins source and sink events, have no screen associated, and are not able to quit.
	by design they implement core functionality..CORE_LIBRARY implements graphic and other
	functions for use by other plugins.
	*/
	G15_PLUGIN_NONE = 0,
	G15_PLUGIN_LCD_CLIENT =1,
	G15_PLUGIN_CORE_KB_INPUT = 2,
	G15_PLUGIN_CORE_OS_KB = 3,
	G15_PLUGIN_LCD_SERVER = 4,
	/* background service with no screen and no keyboard role (e.g. the
	 * logind idle watcher) - run like LCD_SERVER, with the masterlist as
	 * its argument */
	G15_PLUGIN_CORE_SERVICE = 5
};

enum {
	/* plugin RETURN values */
	G15_PLUGIN_QUIT = -1,
	G15_PLUGIN_OK = 0
};

enum {
	/* plugin EVENT types */
	G15_EVENT_KEYPRESS = 1,
	G15_EVENT_VISIBILITY_CHANGED,
	G15_EVENT_USER_FOREGROUND,
	G15_EVENT_MLED,
	G15_EVENT_BACKLIGHT,
	G15_EVENT_CONTRAST,
	G15_EVENT_REQ_PRIORITY,
	G15_EVENT_CYCLE_PRIORITY,
	G15_EVENT_EXITNOW,
	/* core event types */
	G15_COREVENT_KEYPRESS_IN,
	G15_COREVENT_KEYPRESS_OUT
};

enum {
	SCR_HIDDEN = 0,
	SCR_VISIBLE
};

/* plugin global or local */
enum {
	G15_PLUGIN_NONSHARED = 0,
	G15_PLUGIN_SHARED
};

typedef struct lcd_s lcd_t;
typedef struct g15daemon_s g15daemon_t;
typedef struct lcdnode_s lcdnode_t;

typedef struct plugin_event_s plugin_event_t;
typedef struct plugin_info_s plugin_info_t;
typedef struct plugin_s plugin_t;

typedef struct config_items_s config_items_t;
typedef struct config_section_s config_section_t;
typedef struct configfile_s configfile_t;

typedef struct config_items_s {
	config_items_t *next;
	config_items_t *prev;
	config_items_t *head;
	char *key;
	char *value;
	/* G15_CFG_* - where the value came from, so uf_conf_write() can merge
	 * only what the daemon itself set into the file as it is on disk */
	int origin;
}
config_items_s;

enum {
	G15_CFG_FROM_FILE = 0,	/* read from g15daemon.conf */
	G15_CFG_DEFAULT,	/* default filled in by a g15daemon_cfg_read_*() */
	G15_CFG_CHANGED		/* set at runtime by g15daemon_cfg_write_*() */
};

typedef struct config_section_s {
	config_section_t *head;
	config_section_t *next;
	char *sectionname;
	config_items_t *items;
}
config_section_s;

typedef struct configfile_s {
	config_section_t *sections;
}
configfile_s;

typedef struct plugin_info_s {
	/* type - see above for valid defines*/
	int type;
	/* short name of the plugin - used only for logging at the moment */
	char *name;
	/* run thread - will be called every update_msecs milliseconds*/
	int *(*plugin_run) (void *);
	unsigned int update_msecs;
	/* plugin process to be called on close or NULL if there isnt one*/
	void *(*plugin_exit) (void *);
	/* plugin process to be called on EVENT (such as keypress)*/
	int *(*event_handler) (void *);
	/* init func if there is one else NULL*/
	int *(*plugin_init) (void *);
	char *filename;
}
plugin_info_s;

typedef struct plugin_s {
	g15daemon_t *masterlist;
	unsigned int type;
	plugin_info_t *info;
	void *plugin_handle;
	void *args;
}
plugin_s;

typedef struct lcd_s {
	g15daemon_t *masterlist;
	int lcd_type;
	unsigned char buf[LCD_BUFSIZE];
	int max_x;
	int max_y;
	int connection;
	unsigned int mkey_state;
	unsigned int contrast_state;
	unsigned int state_changed;
	/* set to 1 if user manually selected this screen 0 otherwise */
	unsigned int usr_foreground;
	/* set to 1 if screen is never to be user-selectable */
	unsigned int never_select;
	/* only used for plugins */
	plugin_t *g15plugin;
	/* Best-effort identification of the connected process, resolved once
	 * at connect time via peer_ident.c (falls back to "peer <ip>:<port>"
	 * if the owning PID can't be resolved - see peer_ident.h). Used for
	 * the sd_notify STATUS= foreground field and the registered-clients
	 * log line. */
	char client_name[64];
	/* owning PID from the same lookup, 0 if unresolved */
	pid_t client_pid;
	struct timespec connected_at;
}
lcd_s;

typedef struct plugin_event_s {
	unsigned int event;
	unsigned long value;
	lcd_t *lcd;
}
plugin_event_s;

struct lcdnode_s {
	g15daemon_t *list;
	lcdnode_t *prev;
	lcdnode_t *next;
	lcdnode_t *last_priority;
	/* the screen that was in front when this client connected and took
	 * the foreground - restored when this client disconnects while still
	 * in front, so a short-lived popup client (notifications etc.) hands
	 * the LCD back to what the user was looking at, not to whichever
	 * client happens to be its neighbour in the list */
	lcdnode_t *return_to;
	lcd_t *lcd;
};

struct g15daemon_s {
	lcdnode_t *head;
	lcdnode_t *tail;
	lcdnode_t *current;
	void *(*keyboard_handler)(void*);
	struct passwd *nobody;
	volatile unsigned long numclients;
	configfile_t *config;
	/* g15daemon.conf's [Screen Priority]: known apps and the screen last
	 * picked with the cycle key - loaded once in main() before any thread
	 * starts, only touched under lcdlist_mutex (foreground.c) */
	config_section_t *screen_cfg;
	/* Backlight is global, not per-client: the hardware has one LCD and
	 * one keyboard backlight, and per-client levels only ever meant the
	 * light flickering between clients' choices on every screen switch.
	 * Change these only through g15daemon_set_backlight()/
	 * g15daemon_set_backlight_idle() (utility_funcs.c), which serialize
	 * updates and push them to the hardware. */
	unsigned int lcd_backlight_state;
	unsigned int kb_backlight_state;
	/* G15_BACKLIGHT_* mask of lights forced dark by g15_plugin_logind -
	 * both while the session is idle, the LCD only at poweroff. The
	 * levels above are kept for restoring once unmasked. */
	unsigned int backlight_idle;
	unsigned int remote_keyhandler_sock;
	/* /dev/uinput, opened by main() while still root so the uinput plugin
	 * needn't seteuid(0) at runtime; -1 if unavailable */
	int uinput_fd;
	/* systemd status reporting - see sd_notify_util.h and main.c */
	struct timespec start_time;
	unsigned long total_clients_connected;
	double last_draw_ms;
	double min_draw_ms;
	double max_draw_ms;
};

/* Defined (storage allocated) in linked_lists.c/main.c respectively - these
 * must be plain global symbols, not "static", because plugins/g15_plugin_net.c
 * builds into a separately-dlopen'd .so and needs to resolve the *same*
 * mutex instances as the daemon binary via -rdynamic. A "static" declaration
 * here previously gave every translation unit (including each plugin) its
 * own private, mostly-uninitialized copy, so locking provided no actual
 * cross-file mutual exclusion - confirmed via nm showing distinct local 'b'
 * symbols per .o. */
extern pthread_mutex_t lcdlist_mutex;
extern pthread_mutex_t g15lib_mutex;
/* Separate mutex for keypress reads: uf_read_keypresses() polls with a
 * timeout and holds its mutex for the full poll duration, so sharing
 * g15lib_mutex with LCD/LED writes let keyboard_watch_thread's near-
 * continuous idle polling starve the LCD-writing thread for seconds at a
 * time (glibc mutexes aren't FIFO-fair). Keys and LCD/LED content now live
 * on independent kernel devices (evdev vs fbdev/sysfs), so there is no
 * correctness reason to serialize them against each other. */
extern pthread_mutex_t g15keys_mutex;

#ifdef G15DAEMON_BUILD
/* internal g15daemon-only functions */
void g15daemon_init_refresh();
void g15daemon_quit_refresh();
int uf_write_buf_to_g15(lcd_t *lcd);
/* write a pbm format file 'filename' with image contained in 'buf' */
int uf_screendump_pbm(unsigned char *buf,char *filename);
int uf_read_keypresses(unsigned int *keypresses, unsigned int timeout);
/* return the pid of a running copy of g15daemon, else -1 */
int uf_return_running();
/* create a /var/run/g15daemon.pid file, returning 0 on success else -1 */
int uf_create_pidfile();
/* open & run all plugins in the given directory */
int g15_open_all_plugins(g15daemon_t *masterlist, char *plugin_directory);
/* wait up to timeout_sec for plugin threads to end, returns how many are left */
int g15_wait_plugins(int timeout_sec);
/* linked lists */
g15daemon_t *ll_lcdlist_init();
void ll_lcdlist_destroy(g15daemon_t **masterlist);
/* open and parse config file */
int uf_conf_open(g15daemon_t *list, char *filename);
/* write the config file with all keys/sections */
int uf_conf_write(g15daemon_t *list,char *filename);
/* free all memory used by the config subsystem */
void uf_conf_free(g15daemon_t *list);
/* search the list for valid key called "key" in section named "section" return pointer to item or NULL */
config_items_t* uf_search_confitem(config_section_t *section, char *key);
/* generic handler for net clients */
int internal_generic_eventhandler(plugin_event_t *myevent);
#endif

/* the following functions are available for use by plugins */
/* send notification of LCD buffer update */
void g15daemon_send_refresh(lcd_t *lcd);
/* wait on notification of LCD buffer update - 1 if there was one, 0 after
 * a 1s timeout */
int g15daemon_wait_refresh();
/* create a new section */
config_section_t *g15daemon_cfg_load_section(g15daemon_t *masterlist,char *name);
/* return string value from key in sectionname */
char* g15daemon_cfg_read_string(config_section_t *section, char *key, char *defaultval);
/* return float from key in sectionname */
double g15daemon_cfg_read_float(config_section_t *section, char *key, double defaultval);
/* return int from key in sectionname */
int g15daemon_cfg_read_int(config_section_t *section, char *key, int defaultval);
/* return bool as int from key in sectionname */
int g15daemon_cfg_read_bool(config_section_t *section, char *key, int defaultval);
/* add a new key, or update the value of an already existing key, or return -1 if section doesnt exist */
int g15daemon_cfg_write_string(config_section_t *section, char *key, char *val);
int g15daemon_cfg_write_float(config_section_t *section, char *key, double val);
int g15daemon_cfg_write_int(config_section_t *section, char *key, int val);
/* simply write value as On or Off depending on whether val>0 */
int g15daemon_cfg_write_bool(config_section_t *section, char *key, unsigned int val);
/* remoe a key/value pair from named section */
int g15daemon_cfg_remove_key(config_section_t *section, char *key);
/* send event to foreground client's eventlistener */
int g15daemon_send_event(void *caller, unsigned int event, unsigned long value);
/* send a key state to a client socket without blocking (whole value or
 * nothing) */
void g15daemon_send_key(int sock, unsigned long value);
/* open named plugin */
void * g15daemon_dlopen_plugin(char *name,unsigned int library);
/* close plugin with handle <handle> */
int g15daemon_dlclose_plugin(void *handle) ;
/* syslog wrapper */
int g15daemon_log (int priority, const char *fmt, ...);
/* global backlight control - 'which' is a G15_BACKLIGHT_* mask, level is
 * G15_BRIGHTNESS_*. Returns the previous level of the LCD backlight if it
 * is in 'which', else of the keyboard backlight. */
#define G15_BACKLIGHT_LCD 1
#define G15_BACKLIGHT_KB 2
unsigned int g15daemon_set_backlight(g15daemon_t *masterlist, unsigned int which, unsigned int level);
/* force the backlights in the G15_BACKLIGHT_* mask 'dark' dark (0: none),
 * restoring the stored levels (or G15_BRIGHTNESS_BRIGHT if wake_bright) of
 * those no longer in it. Only lights whose state changes are written. */
void g15daemon_set_backlight_idle(g15daemon_t *masterlist, unsigned int dark, unsigned int wake_bright);
/* re-push the current backlight state to the hardware (after a re-init) */
void g15daemon_reapply_backlight(g15daemon_t *masterlist);
/* read the real levels back and adopt outside changes (LIBG15_VERSION >= 1202) */
void g15daemon_sync_backlight(g15daemon_t *masterlist);
/* add new screen */
lcdnode_t *g15daemon_lcdnode_add(g15daemon_t **masterlist) ;
/* add new screen for a named client - a known app doesn't take the
 * foreground from the screen the user last selected (foreground.c) */
lcdnode_t *g15daemon_lcdnode_add_named(g15daemon_t **masterlist, const char *name);
/* stable name of a screen: client process name or plugin name */
const char *g15daemon_screen_name(lcd_t *lcd);
/* remove screen */
void g15daemon_lcdnode_remove (lcdnode_t *oldnode);
/* handy function from xine_utils.c */
void *g15daemon_xmalloc(size_t size) ;
/* threadsafe sleep */
void g15daemon_sleep(int seconds);
/* threadsafe millisecond sleep */
int g15daemon_msleep(int milliseconds) ;
/* return current time in milliseconds */
unsigned int g15daemon_gettime_ms();
/* convert 1byte/pixel buffer to internal g15 format */
void g15daemon_convert_buf(lcd_t *lcd, unsigned char * orig_buf);
#endif
