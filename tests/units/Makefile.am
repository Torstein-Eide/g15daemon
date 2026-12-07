# subdir-objects with per-program flags: the test and the module are both
# foreground.c, and their objects must not share one name
AUTOMAKE_OPTIONS = subdir-objects
check_PROGRAMS = foreground proto
TESTS = $(check_PROGRAMS)
foreground_SOURCES = foreground.c stubs_foreground.c stubs_foreground.h \
	../../g15daemon/foreground.c ../../g15daemon/linked_lists.c
foreground_CPPFLAGS = -DG15DAEMON_BUILD -Wall -I$(top_srcdir)/g15daemon -I$(top_srcdir)/libg15daemon_client
foreground_LDADD = -lpthread
proto_SOURCES = proto.c
proto_CPPFLAGS = -Wall -I$(top_srcdir)/libg15daemon_client
