#include <stdint.h>
/* Print Android liblog output to stderr (no logd in the chroot). */
#include <stdarg.h>
#include <stdio.h>

int __android_log_print(int prio, const char *tag, const char *fmt, ...)
{
	va_list ap;

	(void)prio;
	va_start(ap, fmt);
	fprintf(stderr, "[%s] ", tag ? tag : "?");
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
	return 0;
}

int __android_log_vprint(int prio, const char *tag, const char *fmt,
			 va_list ap)
{
	(void)prio;
	fprintf(stderr, "[%s] ", tag ? tag : "?");
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	return 0;
}

int __android_log_write(int prio, const char *tag, const char *text)
{
	(void)prio;
	fprintf(stderr, "[%s] %s\n", tag ? tag : "?", text ? text : "");
	return 0;
}

#include <stdlib.h>

void __android_log_assert(const char *cond, const char *tag, const char *fmt,
			  ...)
{
	va_list ap;

	fprintf(stderr, "ASSERT[%s] %s: ", tag ? tag : "?",
		cond ? cond : "?");
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	abort();
}

int __android_log_error_write(int tag, const char *subtag, int32_t uid,
			      const char *msg, uint32_t msg_len)
{
	(void)tag;
	(void)uid;
	fprintf(stderr, "[%s] %.*s\n", subtag ? subtag : "?",
		(int)msg_len, msg ? msg : "");
	return 0;
}

void __android_log_set_default_tag(const char *tag) { (void)tag; }
void __android_log_set_logger(void *logger) { (void)logger; }
void __android_log_set_abort_message(void *msg) { (void)msg; }
int __android_log_close(void) { return 0; }
int __android_log_buf_print(int id, int prio, const char *tag,
			    const char *fmt, ...)
{
	va_list ap;

	(void)id; (void)prio;
	va_start(ap, fmt);
	fprintf(stderr, "[%s] ", tag ? tag : "?");
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
	va_end(ap);
	return 0;
}
int __android_log_buf_write(int id, int prio, const char *tag,
			    const char *text)
{
	(void)id; (void)prio;
	fprintf(stderr, "[%s] %s\n", tag ? tag : "?", text ? text : "");
	return 0;
}
int __android_log_is_loggable(int prio, const char *tag, int def)
{
	(void)prio; (void)tag; return def;
}
int __android_log_is_loggable_len(int prio, const char *tag, size_t len,
				  int def)
{
	(void)prio; (void)tag; (void)len; return def;
}
int __android_logger_property_get_bool(const char *key, int def)
{
	(void)key; return def;
}
int __android_log_get_minimum_priority(void) { return 3; }
void __android_log_set_minimum_priority(int prio) { (void)prio; }

void __android_log_set_aborter(void *aborter) { (void)aborter; }
int __android_log_should_log(void *msg) { (void)msg; return 0; }
void *__android_log_get_logger(void) { return 0; }
int __android_log_write_log_message(void *msg) { (void)msg; return 0; }
void __android_log_call_aborter(const char *msg) { (void)msg; abort(); }
int __android_logger_get_log_size(void) { return 0; }
int __android_logger_get_log_readable_size(void) { return 0; }
