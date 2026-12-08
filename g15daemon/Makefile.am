
METASOURCES = AUTO
sbin_PROGRAMS = g15daemon
noinst_PROGRAMS = g15daemontest
noinst_HEADERS = g15logo.h
g15daemon_SOURCES = utility_funcs.c g15daemon.h main.c linked_lists.c foreground.c foreground.h keys.c keys.h backlight.c backlight.h screen.c screen.h cfg.c cfg.h g15_plugins.c sd_notify_util.c sd_notify_util.h
g15daemon_LDADD = -ldl $(LIBSYSTEMD_LIBS)
g15daemon_LDFLAGS = -rdynamic
g15daemontest_SOURCES = lcdclient_test.c
AM_CPPFLAGS = -DG15DAEMON_BUILD -Wall -I$(top_builddir)/libg15daemon_client/
g15daemontest_LDADD = $(top_builddir)/libg15daemon_client/libg15daemon_client.la
include_HEADERS = g15daemon.h
