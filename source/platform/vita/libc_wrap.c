/* Copyright (c) 2026 CavEX: ReCrafted Vita port contributors.
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Repairs for the SDK's libc, installed with the linker's --wrap
 * (vita/CMakeLists.txt):
 *  - It has no C99 length modifiers: "%zu" prints "zu" and leaves its argument
 *    behind, so a later "%s" reads a number as a pointer.
 *  - stdout redirected with freopen loses lines. Text for stdout and stderr
 *    goes straight to the log file instead, so it survives a crash too.
 *  - opendir reports ENOTDIR for a missing folder; the engine tests ENOENT. */
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <psp2/io/fcntl.h>

#include "boot.h"

int __real_vsnprintf(char* out, size_t size, const char* format, va_list args);
int __real_vfprintf(FILE* f, const char* format, va_list args);
size_t __real_fwrite(const void* data, size_t size, size_t count, FILE* f);
int __real_fputs(const char* text, FILE* f);
int __real_fputc(int c, FILE* f);
DIR* __real_opendir(const char* path);

static SceUID s_log = -1;

bool vita_log_open(const char* path) {
	s_log = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
	return s_log >= 0;
}

static bool is_console(FILE* f) {
	return f == stdout || f == stderr;
}

static void log_write(const char* text, size_t length) {
	if(s_log >= 0 && length > 0)
		sceIoWrite(s_log, text, length);
}

void vita_log_direct(const char* text) {
	log_write(text, strlen(text));
}

/* Rewrite z, t (32 bits here) and j (64 bits) to what libc understands.
 * Returns `format` itself when nothing changes, or NULL when out of memory;
 * any other result is for the caller to free. */
static const char* portable_format(const char* format) {
	bool needed = false;
	char* out = NULL;
	size_t n = 0;
	for(int pass = 0; pass < 2; pass++) {
		n = 0;
		for(const char* p = format; *p;) {
			if(pass)
				out[n] = *p;
			n++;
			if(*p++ != '%')
				continue;
			while(*p && strchr("-+ #0123456789.*", *p)) {
				if(pass)
					out[n] = *p;
				n++;
				p++;
			}
			if(*p == 'z' || *p == 't') {
				needed = true;
				p++;
			} else if(*p == 'j') {
				needed = true;
				if(pass)
					out[n] = out[n + 1] = 'l';
				n += 2;
				p++;
			}
			/* the conversion itself, so that "%%" is not read twice */
			if(*p) {
				if(pass)
					out[n] = *p;
				n++;
				p++;
			}
		}
		if(!needed)
			return format;
		if(!pass && !(out = malloc(n + 1)))
			return NULL;
	}
	out[n] = '\0';
	return out;
}

int __wrap_vsnprintf(char* out, size_t size, const char* format, va_list args) {
	const char* f = portable_format(format);
	if(!f)
		return -1;
	int n = __real_vsnprintf(out, size, f, args);
	if(f != format)
		free((void*)f);
	return n;
}

int __wrap_vfprintf(FILE* file, const char* format, va_list args) {
	const char* f = portable_format(format);
	if(!f)
		return -1;
	int n;
	if(is_console(file)) {
		char line[512];
		va_list again;
		va_copy(again, args);
		n = __real_vsnprintf(line, sizeof(line), f, args);
		if(n >= (int)sizeof(line)) {
			char* big = malloc((size_t)n + 1);
			if(big) {
				__real_vsnprintf(big, (size_t)n + 1, f, again);
				log_write(big, (size_t)n);
				free(big);
			} else
				log_write(line, sizeof(line) - 1);
		} else if(n > 0)
			log_write(line, (size_t)n);
		va_end(again);
	} else
		n = __real_vfprintf(file, f, args);
	if(f != format)
		free((void*)f);
	return n;
}

int __wrap_snprintf(char* out, size_t size, const char* format, ...) {
	va_list args;
	va_start(args, format);
	int n = __wrap_vsnprintf(out, size, format, args);
	va_end(args);
	return n;
}

int __wrap_fprintf(FILE* file, const char* format, ...) {
	va_list args;
	va_start(args, format);
	int n = __wrap_vfprintf(file, format, args);
	va_end(args);
	return n;
}

int __wrap_vprintf(const char* format, va_list args) {
	return __wrap_vfprintf(stdout, format, args);
}

int __wrap_printf(const char* format, ...) {
	va_list args;
	va_start(args, format);
	int n = __wrap_vfprintf(stdout, format, args);
	va_end(args);
	return n;
}

/* The compiler turns simple printf calls into these. */
size_t __wrap_fwrite(const void* data, size_t size, size_t count, FILE* file) {
	if(!is_console(file))
		return __real_fwrite(data, size, count, file);
	log_write(data, size * count);
	return count;
}

int __wrap_fputs(const char* text, FILE* file) {
	if(!is_console(file))
		return __real_fputs(text, file);
	log_write(text, strlen(text));
	return 0;
}

int __wrap_fputc(int c, FILE* file) {
	if(!is_console(file))
		return __real_fputc(c, file);
	char byte = (char)c;
	log_write(&byte, 1);
	return (unsigned char)c;
}

int __wrap_putchar(int c) {
	return __wrap_fputc(c, stdout);
}

int __wrap_puts(const char* text) {
	__wrap_fputs(text, stdout);
	return __wrap_fputc('\n', stdout);
}

DIR* __wrap_opendir(const char* path) {
	DIR* dir = __real_opendir(path);
	if(!dir && errno == ENOTDIR) {
		struct stat st;
		errno = 0;
		if(stat(path, &st) == 0 || errno == 0)
			errno = ENOTDIR;
	}
	return dir;
}
