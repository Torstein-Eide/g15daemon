#ifndef G15DAEMON_CFG_H
#define G15DAEMON_CFG_H

#include <g15daemon.h>

/* The g15daemon.conf store. Plugins use the g15daemon_cfg_* calls in
 * g15daemon.h; these are for the daemon itself. */

/* open and parse config file */
int uf_conf_open(g15daemon_t *list, char *filename);
/* write the config file with all keys/sections */
int uf_conf_write(g15daemon_t *list,char *filename);
/* free all memory used by the config subsystem */
void uf_conf_free(g15daemon_t *list);

#endif /* G15DAEMON_CFG_H */
