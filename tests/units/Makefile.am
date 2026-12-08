# subdir-objects with per-program flags: each test has the name of its
# module (foreground.c, keys.c, backlight.c, screen.c, cfg.c), and their objects must not share one name
AUTOMAKE_OPTIONS = subdir-objects
check_PROGRAMS = foreground keys backlight proto screen cfg
TESTS = $(check_PROGRAMS)
foreground_SOURCES = foreground.c stubs_foreground.c stubs_foreground.h \
	../../g15daemon/foreground.c ../../g15daemon/linked_lists.c
foreground_CPPFLAGS = -DG15DAEMON_BUILD -Wall -I$(top_srcdir)/g15daemon -I$(top_srcdir)/libg15daemon_client
foreground_LDADD = -lpthread
keys_SOURCES = keys.c ../../g15daemon/keys.c
keys_CPPFLAGS = -Wall -I$(top_srcdir)/g15daemon
backlight_SOURCES = backlight.c stubs_backlight.c stubs_backlight.h ../../g15daemon/backlight.c
backlight_CPPFLAGS = -DG15DAEMON_BUILD -Wall -I$(top_srcdir)/g15daemon -I$(top_srcdir)/libg15daemon_client
backlight_LDADD = -lpthread
proto_SOURCES = proto.c
proto_CPPFLAGS = -Wall -I$(top_srcdir)/libg15daemon_client
screen_SOURCES = screen.c stubs_screen.c stubs_screen.h ../../g15daemon/screen.c
screen_CPPFLAGS = -DG15DAEMON_BUILD -Wall -I$(top_srcdir)/g15daemon -I$(top_srcdir)/libg15daemon_client
screen_LDADD = -lpthread
cfg_SOURCES = cfg.c stubs_cfg.c ../../g15daemon/cfg.c
cfg_CPPFLAGS = -DG15DAEMON_BUILD -Wall -I$(top_srcdir)/g15daemon -I$(top_srcdir)/libg15daemon_client
cfg_LDADD = -lpthread
