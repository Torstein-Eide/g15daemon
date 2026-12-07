/* Link-time stubs for cfg.c */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <g15daemon.h>

void *g15daemon_xmalloc(size_t size) {
	void *ptr = calloc(1, size ? size : 1);
	if(ptr == NULL)
		abort();
	return ptr;
}

int g15daemon_log(int priority, const char *fmt, ...) {
	va_list ap;
	if(priority > LOG_WARNING)
		return 0;
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	return 0;
}
