/* Link-time stubs for foreground.c and linked_lists.c: an in-memory
 * [Screen Priority] section, and a record of the events and redraw
 * requests the module sends. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libg15.h>
#include <g15daemon.h>
#include "stubs_foreground.h"

unsigned int cycle_key = G15_KEY_L1;
const plugin_info_t generic_info[] = {{0}};

static config_items_t items[STUB_CFG_MAX];
static int nitems;

struct stub_event stub_events[STUB_EVENTS_MAX];
int stub_nevents;
int stub_nrefresh;

void stub_reset(void) {
	int i;
	for(i = 0; i < nitems; i++) {
		free(items[i].key);
		free(items[i].value);
	}
	memset(items, 0, sizeof(items));
	nitems = 0;
	stub_nevents = 0;
	stub_nrefresh = 0;
}

static config_items_t *find(const char *key) {
	int i;
	for(i = 0; i < nitems; i++)
		if(!strcmp(items[i].key, key))
			return &items[i];
	return NULL;
}

const char *stub_cfg(const char *key) {
	config_items_t *item = find(key);
	return item ? item->value : NULL;
}

int g15daemon_cfg_has_key(config_section_t *section, char *key) {
	(void)section;
	return find(key) != NULL;
}

char *g15daemon_cfg_read_string(config_section_t *section, char *key, char *defaultval, char *buf, size_t len) {
	config_items_t *item = find(key);
	(void)section;
	snprintf(buf, len, "%s", item ? item->value : defaultval);
	return buf;
}

int g15daemon_cfg_write_string(config_section_t *section, char *key, char *val) {
	config_items_t *item = find(key);
	(void)section;
	if(item == NULL) {
		if(nitems == STUB_CFG_MAX)
			abort();
		item = &items[nitems++];
		item->key = strdup(key);
	} else
		free(item->value);
	item->value = strdup(val);
	return 0;
}

int g15daemon_send_event(void *caller, unsigned int event, unsigned long value) {
	if(stub_nevents == STUB_EVENTS_MAX)
		abort();
	stub_events[stub_nevents].caller = caller;
	stub_events[stub_nevents].event = event;
	stub_events[stub_nevents].value = value;
	stub_nevents++;
	return 0;
}

void g15daemon_send_refresh(lcd_t *lcd) {
	(void)lcd;
	stub_nrefresh++;
}

int g15daemon_log(int priority, const char *fmt, ...) {
	(void)priority;
	(void)fmt;
	return 0;
}

void *g15daemon_xmalloc(size_t size) {
	void *ptr = calloc(1, size ? size : 1);
	if(ptr == NULL)
		abort();
	return ptr;
}
