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
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>
#include <sys/stat.h>
#include <pthread.h>
#include <g15daemon.h>
#include "cfg.h"

/* every public call takes cfg_mutex; inside the store the *_unlocked
 * versions are called. It is the innermost lock (lcdlist_mutex ->
 * cfg_mutex) and takes no other. */
static pthread_mutex_t cfg_mutex = PTHREAD_MUTEX_INITIALIZER;

static void cfg_lock(void) {
	pthread_mutex_lock(&cfg_mutex);
}

static void cfg_unlock(void) {
	pthread_mutex_unlock(&cfg_mutex);
}

static void uf_conf_free_unlocked(g15daemon_t *list);
static int uf_conf_write_unlocked(g15daemon_t *list,char *filename);
static config_items_t* uf_search_confitem_unlocked(config_section_t *section, char *key);
static config_section_t * g15daemon_cfg_load_section_unlocked(g15daemon_t *masterlist,char *name);
static int g15daemon_cfg_write_string_unlocked(config_section_t *section, char *key, char *val);
static int g15daemon_cfg_remove_key_unlocked(config_section_t *section, char *key);
static int g15daemon_cfg_read_bool_unlocked(config_section_t *section, char *key, int defaultval);
static int g15daemon_cfg_read_int_unlocked(config_section_t *section, char *key, int defaultval);
static double g15daemon_cfg_read_float_unlocked(config_section_t *section, char *key, double defaultval);
static char* g15daemon_cfg_read_string_unlocked(config_section_t *section, char *key, char *defaultval);
static int uf_conf_open_unlocked(g15daemon_t *list, char *filename);
static config_section_t* uf_search_confsection(g15daemon_t *list,char *sectionname);

/* free all memory used by the config subsystem */
static void uf_conf_free_unlocked(g15daemon_t *list){
	config_section_t *section;
	if(list->config==NULL)
		return;
	section=list->config->sections;
	config_items_t *tmpitem=NULL;
	config_section_t *tmpsection=section;
	while(tmpsection!=NULL){
		tmpitem=section->items;
		if(section->sectionname){
			free(section->sectionname);
			while(section->items!=NULL){
				if(tmpitem->key!=NULL)
					free(tmpitem->key);
				if(tmpitem->value!=NULL)
					free(tmpitem->value);
				tmpitem=section->items->next;
					free(section->items);
				section->items=tmpitem;
			}
		}
		tmpsection=section->next;
		free(section);
		section=tmpsection;
	}
	free(section);
	free(list->config);
	list->config=NULL;
}

/* true if the file at path holds exactly len bytes equal to buf */
static int uf_file_equals(const char *path, const char *buf, size_t len) {
	struct stat st;
	char *cur;
	int fd, same = 0;
	if((fd = open(path, O_RDONLY)) < 0)
		return 0;
	if(fstat(fd, &st) == 0 && (size_t)st.st_size == len) {
		cur = malloc(len + 1);
		if(cur && read(fd, cur, len) == (ssize_t)len)
			same = memcmp(cur, buf, len) == 0;
		free(cur);
	}
	close(fd);
	return same;
}

static int uf_cfg_set(config_section_t *section, char *key, char *val, int origin);

/* Merge what the daemon set at runtime (and defaults it filled in) into
 * `disk`, the file as it is now. Writing the copy loaded at startup back
 * instead threw away every edit made to the file while the daemon ran -
 * the usual edit-then-`systemctl restart` lost the edit at the stop. */
static void uf_conf_merge(configfile_t *mem, g15daemon_t *disk) {
	config_section_t *sec;
	config_items_t *item;
	for(sec = mem->sections; sec != NULL; sec = sec->next) {
		config_section_t *dsec = NULL;
		if(sec->sectionname == NULL)
			continue;
		for(item = sec->items; item != NULL; item = item->next) {
			if(item->key == NULL || item->origin == G15_CFG_FROM_FILE)
				continue;
			if(dsec == NULL)
				dsec = g15daemon_cfg_load_section_unlocked(disk, sec->sectionname);
			/* runtime changes win; defaults only fill in missing keys */
			if(item->origin == G15_CFG_CHANGED || uf_search_confitem_unlocked(dsec, item->key) == NULL)
				uf_cfg_set(dsec, item->key, item->value, item->origin);
		}
	}
}

/* write the config file: the file as it is on disk now plus what the
 * daemon changed (see uf_conf_merge()). Skipped when that changes
 * nothing; otherwise written to a temp file next to the real one (through
 * a symlink), fsync()ed and renamed over it, so a crash or power cut
 * during poweroff can't leave it empty or half-written */
static int uf_conf_write_unlocked(g15daemon_t *list,char *filename){
	config_section_t *foo;
	config_items_t * item=NULL;
	char *buf = NULL;
	size_t len = 0;
	char target[PATH_MAX];
	char tmpname[PATH_MAX + 16];
	FILE *out;
	int fd, ok;
	g15daemon_t disk;

	/* write next to the real file if the path is a symlink */
	if(realpath(filename, target) == NULL)
		snprintf(target, sizeof(target), "%s", filename);

	memset(&disk, 0, sizeof(disk));
	if(uf_conf_open_unlocked(&disk, target) == 0) {
		uf_conf_merge(list->config, &disk);
		foo = disk.config->sections;
	}
	else
		foo = list->config->sections;	/* no readable file - write ours */

	if((out = open_memstream(&buf, &len)) == NULL) {
		uf_conf_free_unlocked(&disk);
		return -1;
	}
	fprintf(out,"# G15Daemon Configuration File\n# any items entered before a [section] header\n# will be in the Global config space\n# comments you wish to keep should start with a semicolon';'\n");
	while(foo!=NULL){
		if(foo->sectionname!=NULL){
			fprintf(out,"\n[%s]\n",foo->sectionname);
			for(item=foo->items; item!=NULL; item=item->next){
				if(item->key==NULL)
					continue;
				if(item->key[0]==';') // comment
					fprintf(out,"%s\n",item->key);
				else
					fprintf(out,"%s: %s\n",item->key, item->value);
			}
		}
		foo=foo->next;
	}
	ok = fclose(out) == 0;
	uf_conf_free_unlocked(&disk);
	if(!ok) {
		free(buf);
		return -1;
	}

	if(uf_file_equals(target, buf, len)) {
		free(buf);
		return 0;
	}
	snprintf(tmpname, sizeof(tmpname), "%s.XXXXXX", target);
	if((fd = mkstemp(tmpname)) < 0) {
		g15daemon_log(LOG_WARNING, "uf_conf_write(): %s: %s", tmpname, strerror(errno));
		free(buf);
		return -1;
	}
	ok = fchmod(fd, 0644) == 0 &&
	     write(fd, buf, len) == (ssize_t)len &&
	     fsync(fd) == 0;
	if(close(fd) != 0)
		ok = 0;
	if(ok && rename(tmpname, target) != 0)
		ok = 0;
	if(!ok) {
		g15daemon_log(LOG_WARNING, "uf_conf_write(): %s: %s", target, strerror(errno));
		unlink(tmpname);
	}
	free(buf);
	return ok ? 0 : -1;
}

/* search the list for valid section name return pointer to section, or NULL otherwise */
static config_section_t* uf_search_confsection(g15daemon_t *list,char *sectionname){
	config_section_t *section=list->config->sections;
	while(section!=NULL){
		if(0==strcmp((char*)section->sectionname,(char*)sectionname))
			break;
		section=section->next;
	}
	return section;
}

/* search the list for valid key called "key" in section named "section" return pointer to item or NULL */
static config_items_t* uf_search_confitem_unlocked(config_section_t *section, char *key){
	config_items_t * item=NULL;
	if(section!=NULL){
		item=section->items;
		while(item!=NULL){
			if(0==strcmp((char*)item->key,(char*)key))
			break;
			item=item->next;
		}
	}
	return item;
}

/* return pointer to section, or create a new section if it doesnt exist */
static config_section_t * g15daemon_cfg_load_section_unlocked(g15daemon_t *masterlist,char *name) {
	config_section_t *new = NULL;
	if((new=uf_search_confsection(masterlist,name))!=NULL)
		return new;
	new = g15daemon_xmalloc(sizeof(config_section_t));
		new->head = new;
		new->next = NULL;;
		new->sectionname=strdup(name);
	if(!masterlist->config->sections){
		masterlist->config->sections=new;
		masterlist->config->sections->head = new;
		}
		else {
		masterlist->config->sections->head->next=new;
		masterlist->config->sections->head = new;
		}
	return new;
}

/* add a new key, or update the value of an already existing key, or return -1 if section doesnt exist */
/* add or update key with the given G15_CFG_* origin. An updated value's
 * old string is not freed: g15daemon_cfg_read_string() hands it out to
 * plugins, which may still hold it */
static int uf_cfg_set(config_section_t *section, char *key, char *val, int origin){
	config_items_t *new = NULL;
	if(section==NULL)
		return -1;
	if((new=uf_search_confitem_unlocked(section, key))){
		new->value=strdup(val);
		/* a default never downgrades what the file or the daemon set */
		if(origin > new->origin || origin == G15_CFG_CHANGED)
			new->origin=origin;
	}
	else{
		new=g15daemon_xmalloc(sizeof(config_items_t));
		new->head=new;
		new->next=NULL;
		new->key=strdup(key);
		new->value=strdup(val);
		new->origin=origin;
		if(!section->items){
			new->prev=NULL;
			section->items=new;
			section->items->head=new;
		}
		else{
			new->prev=section->items->head;
			section->items->head->next=new;
			section->items->head=new;
		}
	}
	return 0;
}

/* add a new key, or update the value of an already existing key, or return -1 if section doesnt exist */
static int g15daemon_cfg_write_string_unlocked(config_section_t *section, char *key, char *val){
	return uf_cfg_set(section, key, val, G15_CFG_CHANGED);
}

/* remove a key/value pair from named section. The list: section->items is
 * the first item, whose ->head is the last one (where
 * g15daemon_cfg_write_string() appends). This used to free the only item
 * twice and point the append cursor at the wrong item when removing from
 * the middle, dropping everything after it on the next append. */
static int g15daemon_cfg_remove_key_unlocked(config_section_t *section, char *key){
	config_items_t *item, *prev, *next;
	if(section==NULL)
		return -1;
	if((item=uf_search_confitem_unlocked(section, key))==NULL)
		return 0;
	prev=item->prev;
	next=item->next;
	if(prev)
		prev->next=next;
	if(next)
		next->prev=prev;
	if(section->items==item) {
		config_items_t *last = item->head;
		section->items=next;
		if(next)
			next->head = (last==item) ? next : last;
	}
	else if(section->items->head==item)
		section->items->head=prev;
	free(item->key);
	free(item->value);
	free(item);
	return 0;
}

int g15daemon_cfg_write_int(config_section_t *section, char *key, int val) {
	char tmp[1024];
	snprintf(tmp,1024,"%i",val);
	return g15daemon_cfg_write_string(section, key, tmp);
}

int g15daemon_cfg_write_float(config_section_t *section, char *key, double val) {
	char tmp[1024];
	snprintf(tmp,1024,"%f",val);
	return g15daemon_cfg_write_string(section, key, tmp);
}

/* simply write value as On or Off depending on whether val>0 */
int g15daemon_cfg_write_bool(config_section_t *section, char *key, unsigned int val) {
	char tmp[1024];
	snprintf(tmp,1024,"%s",val?"On":"Off");
	return g15daemon_cfg_write_string(section, key, tmp);
}

/* the config read functions will either return a value from the config file, or the default value, which will be written to the config file if the key doesnt exist */

/* return bool as int from key in sectionname */
static int g15daemon_cfg_read_bool_unlocked(config_section_t *section, char *key, int defaultval) {
	config_items_t *item = uf_search_confitem_unlocked(section, key);
	if(item){
		return strncmp(item->value,"On",2)==0;
	}
	uf_cfg_set(section, key, defaultval ? "On" : "Off", G15_CFG_DEFAULT);
	return defaultval;
}

/* return int from key in sectionname */
static int g15daemon_cfg_read_int_unlocked(config_section_t *section, char *key, int defaultval) {
	config_items_t *item = uf_search_confitem_unlocked(section, key);
	if(item){
		return atoi(item->value);
	}
	{
		char tmp[32];
		snprintf(tmp,sizeof(tmp),"%i",defaultval);
		uf_cfg_set(section, key, tmp, G15_CFG_DEFAULT);
	}
	return defaultval;
}

/* return float from key in sectionname */
static double g15daemon_cfg_read_float_unlocked(config_section_t *section, char *key, double defaultval) {
	config_items_t *item = uf_search_confitem_unlocked(section, key);
	if(item){
		return atof(item->value);
	}
	{
		char tmp[64];
		snprintf(tmp,sizeof(tmp),"%f",defaultval);
		uf_cfg_set(section, key, tmp, G15_CFG_DEFAULT);
	}
	return defaultval;
}

/* return string value from key in sectionname */
static char* g15daemon_cfg_read_string_unlocked(config_section_t *section, char *key, char *defaultval) {
	config_items_t *item = uf_search_confitem_unlocked(section, key);
	if(item){
		return item->value;
	}
	uf_cfg_set(section, key, defaultval, G15_CFG_DEFAULT);
	return defaultval;
}

/* strip leading and trailing whitespace in place, returning the new start */
static char *uf_trim(char *str) {
	size_t len;
	while(isspace((unsigned char)*str))
		str++;
	len = strlen(str);
	while(len && isspace((unsigned char)str[len-1]))
		str[--len] = '\0';
	return str;
}

static int uf_conf_open_unlocked(g15daemon_t *list, char *filename) {
	char *buffer, *lines;
	int config_fd=-1;
	char *start;
	char *bar = NULL;
	ssize_t got;
	struct stat stats;
	config_section_t *section=NULL;
	list->config=g15daemon_xmalloc(sizeof(configfile_t));
	list->config->sections=NULL;
	/* open() then fstat() - lstat() on a symlinked conf (NixOS, dotfile
	 * managers) returned the link's length, so only that many bytes of
	 * the file were parsed and the rest lost on the next write */
	if ((config_fd = open(filename, O_RDONLY)) < 0)
		return -1;
	if (fstat(config_fd, &stats) == -1) {
		close(config_fd);
		return -1;
	}
	buffer = g15daemon_xmalloc(stats.st_size + 1);
	got = read(config_fd, buffer, stats.st_size);
	close(config_fd);
	if (got < 0) {
		free(buffer);
		return -1;
	}
	buffer[got] = '\0';
	lines=strtok_r(buffer,"\n",&bar);
	while(lines!=NULL){
		start=uf_trim(lines);
		if(start[0]=='#' || start[0]=='\0'){
			/* header/blank - ignore
			 * comments start with ; and can be produced like so:
			 * g15daemon_cfg_write_string(noload_cfg,"; Plugins in this section will not be loaded on start","");
			 * the value parameter must not be used.
			 */
		} else if(start[0]=='[' && start[strlen(start)-1]==']') { /* section title */
			start[strlen(start)-1] = '\0';
			section = g15daemon_cfg_load_section_unlocked(list,uf_trim(start+1));
		}
		else{
			/*section keys */
			char *sep, *key, *val;
			if(section==NULL){
				/* create an internal section "Global" which is the default for items not under a [section] header */
				section=g15daemon_cfg_load_section_unlocked(list,"Global");
			}
			/* split on the first ':' or '=' only - the value keeps any
			 * later ones (commands like "env DISPLAY=:0 ..."). A ';'
			 * comment is kept whole: the writer only writes its key */
			if(start[0]==';')
				sep = start + strlen(start);
			else
				sep = start + strcspn(start, ":=");
			if(*sep) {
				*sep = '\0';
				val = uf_trim(sep+1);
			}
			else
				val = "";
			key = uf_trim(start);
			uf_cfg_set(section,key,val,G15_CFG_FROM_FILE);
		}
		lines=strtok_r(NULL,"\n",&bar);
	}
	free(buffer);
	return 0;
}

void uf_conf_free(g15daemon_t *list) {
	cfg_lock();
	uf_conf_free_unlocked(list);
	cfg_unlock();
}

int uf_conf_write(g15daemon_t *list,char *filename) {
	int ret;
	cfg_lock();
	ret = uf_conf_write_unlocked(list, filename);
	cfg_unlock();
	return ret;
}

config_items_t* uf_search_confitem(config_section_t *section, char *key) {
	config_items_t* ret;
	cfg_lock();
	ret = uf_search_confitem_unlocked(section, key);
	cfg_unlock();
	return ret;
}

config_section_t * g15daemon_cfg_load_section(g15daemon_t *masterlist,char *name) {
	config_section_t * ret;
	cfg_lock();
	ret = g15daemon_cfg_load_section_unlocked(masterlist, name);
	cfg_unlock();
	return ret;
}

int g15daemon_cfg_write_string(config_section_t *section, char *key, char *val) {
	int ret;
	cfg_lock();
	ret = g15daemon_cfg_write_string_unlocked(section, key, val);
	cfg_unlock();
	return ret;
}

int g15daemon_cfg_remove_key(config_section_t *section, char *key) {
	int ret;
	cfg_lock();
	ret = g15daemon_cfg_remove_key_unlocked(section, key);
	cfg_unlock();
	return ret;
}

int g15daemon_cfg_read_bool(config_section_t *section, char *key, int defaultval) {
	int ret;
	cfg_lock();
	ret = g15daemon_cfg_read_bool_unlocked(section, key, defaultval);
	cfg_unlock();
	return ret;
}

int g15daemon_cfg_read_int(config_section_t *section, char *key, int defaultval) {
	int ret;
	cfg_lock();
	ret = g15daemon_cfg_read_int_unlocked(section, key, defaultval);
	cfg_unlock();
	return ret;
}

double g15daemon_cfg_read_float(config_section_t *section, char *key, double defaultval) {
	double ret;
	cfg_lock();
	ret = g15daemon_cfg_read_float_unlocked(section, key, defaultval);
	cfg_unlock();
	return ret;
}

char* g15daemon_cfg_read_string(config_section_t *section, char *key, char *defaultval) {
	char* ret;
	cfg_lock();
	ret = g15daemon_cfg_read_string_unlocked(section, key, defaultval);
	cfg_unlock();
	return ret;
}

int uf_conf_open(g15daemon_t *list, char *filename) {
	int ret;
	cfg_lock();
	ret = uf_conf_open_unlocked(list, filename);
	cfg_unlock();
	return ret;
}
