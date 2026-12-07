/* Tests for foreground.c through its interface and the list operations
 * of linked_lists.c. They record the behaviour as it is now. */

#include <stdio.h>
#include <string.h>
#include <libg15.h>
#include <g15daemon.h>
#include "foreground.h"
#include "stubs_foreground.h"

static int failures;

#define CHECK(cond) do { \
	if(!(cond)) { \
		fprintf(stderr, "%s:%d: %s: CHECK(%s) failed\n", __FILE__, __LINE__, __func__, #cond); \
		failures++; \
	} \
} while(0)

static config_section_t screen_cfg;
static g15daemon_t *list;

/* the placeholder tail node stands for the Clock plugin */
static void setup(const char *last_selected, const char *known) {
	char key[96];
	stub_reset();
	list = ll_lcdlist_init();
	snprintf(list->tail->lcd->client_name, sizeof(list->tail->lcd->client_name), "Clock");
	list->screen_cfg = &screen_cfg;
	if(last_selected)
		g15daemon_cfg_write_string(&screen_cfg, "Last Selected", (char *)last_selected);
	if(known) {
		snprintf(key, sizeof(key), "Known.%s", known);
		g15daemon_cfg_write_string(&screen_cfg, key, "Yes");
	}
}

static void teardown(void) {
	ll_lcdlist_destroy(&list);
}

static lcdnode_t *add(const char *name) {
	return g15daemon_lcdnode_add_named(&list, name);
}

static void known(const char *name) {
	char key[96];
	snprintf(key, sizeof(key), "Known.%s", name);
	g15daemon_cfg_write_string(&screen_cfg, key, "Yes");
}

static void test_new_screen_takes_front(void) {
	lcdnode_t *a;
	setup("Clock", NULL);
	a = add("app");
	CHECK(list->current == a);
	CHECK(a->return_to == list->tail);
	CHECK(stub_cfg("Known.app") && !strcmp(stub_cfg("Known.app"), "Yes"));
	teardown();
}

static void test_known_screen_joins_behind_selection(void) {
	lcdnode_t *a;
	setup("Clock", "app");
	a = add("app");
	CHECK(list->current == list->tail);
	CHECK(a->return_to == NULL);
	CHECK(!g15daemon_fg_is_front(a));
	teardown();
}

static void test_selected_screen_takes_front(void) {
	lcdnode_t *a;
	setup("app", "app");
	list->tail->lcd->usr_foreground = 1;
	a = add("app");
	CHECK(list->current == a);
	CHECK(g15daemon_fg_is_user_selected(a));
	CHECK(!list->tail->lcd->usr_foreground);
	teardown();
}

static void test_known_screen_takes_front_without_selection(void) {
	lcdnode_t *a;
	setup("other", "app");
	a = add("app");
	CHECK(list->current == a);
	CHECK(!g15daemon_fg_is_user_selected(a));
	teardown();
}

static void test_untracked_names_take_front(void) {
	lcdnode_t *a, *p;
	setup("Clock", NULL);
	a = add(NULL);
	CHECK(list->current == a);
	p = add("peer 127.0.0.1:4000");
	CHECK(list->current == p);
	CHECK(p->return_to == a);
	CHECK(stub_cfg("Known.peer 127.0.0.1:4000") == NULL);
	teardown();
}

static void test_cycle(void) {
	lcdnode_t *a, *b;
	int n;
	setup(NULL, NULL);
	a = add("A");
	b = add("B");
	CHECK(list->current == b);
	a->lcd->state_changed = 0;
	n = stub_nevents;
	g15daemon_fg_cycle(list);
	CHECK(list->current == a);
	CHECK(a->lcd->state_changed);
	CHECK(g15daemon_fg_is_user_selected(a));
	CHECK(!g15daemon_fg_is_user_selected(b));
	CHECK(a->last_priority == a);
	CHECK(stub_cfg("Last Selected") && !strcmp(stub_cfg("Last Selected"), "A"));
	CHECK(stub_nevents == n + 2);
	CHECK(stub_events[n].caller == b->lcd);
	CHECK(stub_events[n].event == G15_EVENT_VISIBILITY_CHANGED);
	CHECK(stub_events[n].value == SCR_HIDDEN);
	CHECK(stub_events[n + 1].caller == a->lcd);
	CHECK(stub_events[n + 1].value == SCR_VISIBLE);
	g15daemon_fg_cycle(list);
	CHECK(list->current == list->tail);
	g15daemon_fg_cycle(list);
	CHECK(list->current == b);
	teardown();
}

static void test_cycle_skips_never_select(void) {
	lcdnode_t *a;
	setup(NULL, NULL);
	a = add("A");
	add("B");
	g15daemon_fg_never_select(a);
	g15daemon_fg_cycle(list);
	CHECK(list->current == list->tail);
	teardown();
}

static void test_cycle_all_never_select_stops(void) {
	lcdnode_t *a, *b;
	setup(NULL, NULL);
	a = add("A");
	b = add("B");
	g15daemon_fg_never_select(a);
	g15daemon_fg_never_select(b);
	list->tail->lcd->never_select = 1;
	g15daemon_fg_cycle(list);
	CHECK(list->current != NULL);
	teardown();
}

static void test_request_toggles(void) {
	lcdnode_t *p;
	int n, r;
	setup("Clock", "pop");
	p = add("pop");
	CHECK(!g15daemon_fg_is_front(p));
	n = stub_nevents;
	r = stub_nrefresh;
	g15daemon_fg_request(p);
	CHECK(g15daemon_fg_is_front(p));
	CHECK(p->return_to == list->tail);
	CHECK(p->last_priority == list->tail);
	CHECK(stub_nrefresh == r + 1);
	/* no VISIBILITY events on a request, unlike the cycle key */
	CHECK(stub_nevents == n);
	g15daemon_fg_request(p);
	CHECK(list->current == list->tail);
	CHECK(p->last_priority == NULL);
	teardown();
}

static void test_leave_returns_to_covered_screen(void) {
	lcdnode_t *p;
	setup("Clock", "pop");
	p = add("pop");
	g15daemon_fg_request(p);
	g15daemon_lcdnode_remove(p);
	CHECK(list->current == list->tail);
	CHECK(list->numclients == 0);
	teardown();
}

static void test_stacked_popups_unwind(void) {
	lcdnode_t *p1, *p2;
	setup("Clock", "p1");
	known("p2");
	p1 = add("p1");
	g15daemon_fg_request(p1);
	p2 = add("p2");
	CHECK(list->current == p1);
	g15daemon_fg_request(p2);
	CHECK(p2->return_to == p1);
	g15daemon_lcdnode_remove(p1);
	CHECK(list->current == p2);
	CHECK(p2->return_to == list->tail);
	g15daemon_lcdnode_remove(p2);
	CHECK(list->current == list->tail);
	teardown();
}

static void test_leave_clears_pointers_to_node(void) {
	lcdnode_t *a, *p;
	setup(NULL, NULL);
	a = add("A");
	g15daemon_cfg_write_string(&screen_cfg, "Last Selected", "A");
	known("pop");
	p = add("pop");
	CHECK(list->current == a);
	g15daemon_fg_request(p);
	CHECK(p->last_priority == a);
	g15daemon_lcdnode_remove(a);
	CHECK(p->last_priority == NULL);
	CHECK(p->return_to == list->tail);
	CHECK(list->current == p);
	teardown();
}

int main(void) {
	test_new_screen_takes_front();
	test_known_screen_joins_behind_selection();
	test_selected_screen_takes_front();
	test_known_screen_takes_front_without_selection();
	test_untracked_names_take_front();
	test_cycle();
	test_cycle_skips_never_select();
	test_cycle_all_never_select_stops();
	test_request_toggles();
	test_leave_returns_to_covered_screen();
	test_stacked_popups_unwind();
	test_leave_clears_pointers_to_node();
	if(failures)
		fprintf(stderr, "%d check(s) failed\n", failures);
	return failures ? 1 : 0;
}
