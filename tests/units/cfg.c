/* Tests for cfg.c through its interface, on files in a temporary
 * directory. */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <g15daemon.h>
#include "cfg.h"

static int failures;
static char dir[] = "/tmp/g15daemon-cfg-test.XXXXXX";
static char path[sizeof(dir) + 32];

#define CHECK(cond) do { \
	if(!(cond)) { \
		fprintf(stderr, "%s:%d: %s: CHECK(%s) failed\n", __FILE__, __LINE__, __func__, #cond); \
		failures++; \
	} \
} while(0)

static void die(const char *what) {
	fprintf(stderr, "%s: %s\n", what, strerror(errno));
	exit(2);
}

static void write_file(const char *text) {
	size_t len = strlen(text);
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if(fd < 0)
		die("open");
	if(write(fd, text, len) != (ssize_t)len)
		die("write");
	if(close(fd) != 0)
		die("close");
}

/* the file's text, in a static buffer */
static const char *read_file(void) {
	static char buf[8192];
	ssize_t got;
	int fd = open(path, O_RDONLY);
	if(fd < 0)
		die("open");
	got = read(fd, buf, sizeof(buf) - 1);
	if(got < 0)
		die("read");
	if(close(fd) != 0)
		die("close");
	buf[got] = '\0';
	return buf;
}

static ino_t inode(void) {
	struct stat st;
	if(stat(path, &st) != 0)
		die("stat");
	return st.st_ino;
}

static g15daemon_t list;

static void load(const char *text) {
	write_file(text);
	memset(&list, 0, sizeof(list));
	CHECK(uf_conf_open(&list, path) == 0);
}

static void test_parse(void) {
	char buf[256];
	config_section_t *sec;
	load("# header\n"
	     "[Global]\n"
	     "Use MR as Cycle Key: On\n"
	     "; a comment: with a colon = and equals\n"
	     "[Idle Monitor]\n"
	     "Idle Command: env DISPLAY=:0 xset dpms force off\n"
	     "  spaced = value  \n");
	sec = g15daemon_cfg_load_section(&list, "Global");
	CHECK(g15daemon_cfg_read_bool(sec, "Use MR as Cycle Key", 0) == 1);
	sec = g15daemon_cfg_load_section(&list, "Idle Monitor");
	CHECK(!strcmp(g15daemon_cfg_read_string(sec, "Idle Command", "", buf, sizeof(buf)),
		      "env DISPLAY=:0 xset dpms force off"));
	CHECK(!strcmp(g15daemon_cfg_read_string(sec, "spaced", "", buf, sizeof(buf)), "value"));
	CHECK(!g15daemon_cfg_has_key(sec, "missing"));
	CHECK(!g15daemon_cfg_has_key(NULL, "missing"));
	uf_conf_free(&list);
}

static void test_comment_survives_write(void) {
	load("[Global]\n; a comment: with a colon = and equals\nA: 1\n");
	g15daemon_cfg_write_int(g15daemon_cfg_load_section(&list, "Global"), "A", 2);
	CHECK(uf_conf_write(&list, path) == 0);
	CHECK(strstr(read_file(), "\n; a comment: with a colon = and equals\n") != NULL);
	CHECK(strstr(read_file(), "\nA: 2\n") != NULL);
	uf_conf_free(&list);
}

static void test_defaults(void) {
	config_section_t *sec;
	load("[Clock]\nDigital: Off\n");
	sec = g15daemon_cfg_load_section(&list, "Clock");
	CHECK(g15daemon_cfg_read_bool(sec, "Digital", 1) == 0);
	CHECK(g15daemon_cfg_read_bool(sec, "ShowDate", 1) == 1);
	CHECK(g15daemon_cfg_has_key(sec, "ShowDate"));
	CHECK(uf_conf_write(&list, path) == 0);
	CHECK(strstr(read_file(), "\nDigital: Off\n") != NULL);
	CHECK(strstr(read_file(), "\nShowDate: On\n") != NULL);
	uf_conf_free(&list);
}

static void test_runtime_change_wins_over_disk_edit(void) {
	config_section_t *sec;
	load("[Screen Priority]\nLast Selected: Clock\n[Global]\nB: old\n");
	sec = g15daemon_cfg_load_section(&list, "Screen Priority");
	g15daemon_cfg_write_string(sec, "Last Selected", "g15stats");
	write_file("[Screen Priority]\nLast Selected: edited\n[Global]\nB: edited\nC: new\n");
	CHECK(uf_conf_write(&list, path) == 0);
	CHECK(strstr(read_file(), "\nLast Selected: g15stats\n") != NULL);
	CHECK(strstr(read_file(), "\nB: edited\n") != NULL);
	CHECK(strstr(read_file(), "\nC: new\n") != NULL);
	uf_conf_free(&list);
}

static void test_unchanged_file_not_rewritten(void) {
	ino_t before;
	load("[Global]\nA: 1\n");
	CHECK(uf_conf_write(&list, path) == 0);
	uf_conf_free(&list);
	load(read_file());
	before = inode();
	CHECK(uf_conf_write(&list, path) == 0);
	CHECK(inode() == before);
	uf_conf_free(&list);
}

static void test_remove_key(void) {
	config_section_t *sec;
	load("[S]\nonly: 1\n");
	sec = g15daemon_cfg_load_section(&list, "S");
	CHECK(g15daemon_cfg_remove_key(sec, "only") == 0);
	CHECK(!g15daemon_cfg_has_key(sec, "only"));
	g15daemon_cfg_write_string(sec, "after", "x");
	CHECK(g15daemon_cfg_has_key(sec, "after"));
	uf_conf_free(&list);

	load("[S]\na: 1\nb: 2\nc: 3\n");
	sec = g15daemon_cfg_load_section(&list, "S");
	CHECK(g15daemon_cfg_remove_key(sec, "b") == 0);
	g15daemon_cfg_write_string(sec, "d", "4");
	CHECK(g15daemon_cfg_remove_key(sec, "a") == 0);
	g15daemon_cfg_write_string(sec, "e", "5");
	CHECK(g15daemon_cfg_remove_key(sec, "e") == 0);
	g15daemon_cfg_write_string(sec, "f", "6");
	CHECK(!g15daemon_cfg_has_key(sec, "a") && !g15daemon_cfg_has_key(sec, "b") &&
	      !g15daemon_cfg_has_key(sec, "e"));
	CHECK(g15daemon_cfg_has_key(sec, "c") && g15daemon_cfg_has_key(sec, "d") &&
	      g15daemon_cfg_has_key(sec, "f"));
	uf_conf_free(&list);
}

static void test_read_string_copies(void) {
	char small[4], buf[64];
	config_section_t *sec;
	load("[S]\nk: abcdef\n");
	sec = g15daemon_cfg_load_section(&list, "S");
	CHECK(!strcmp(g15daemon_cfg_read_string(sec, "k", "", small, sizeof(small)), "abc"));
	g15daemon_cfg_read_string(sec, "k", "", buf, sizeof(buf));
	g15daemon_cfg_write_string(sec, "k", "new");
	CHECK(!strcmp(buf, "abcdef"));
	CHECK(!strcmp(g15daemon_cfg_read_string(sec, "k", "", buf, sizeof(buf)), "new"));
	uf_conf_free(&list);
}

int main(void) {
	if(mkdtemp(dir) == NULL)
		die("mkdtemp");
	snprintf(path, sizeof(path), "%s/g15daemon.conf", dir);
	test_parse();
	test_comment_survives_write();
	test_defaults();
	test_runtime_change_wins_over_disk_edit();
	test_unchanged_file_not_rewritten();
	test_remove_key();
	test_read_string_copies();
	if(unlink(path) != 0)
		die("unlink");
	if(rmdir(dir) != 0)
		die("rmdir");
	if(failures)
		fprintf(stderr, "%d check(s) failed\n", failures);
	return failures ? 1 : 0;
}
