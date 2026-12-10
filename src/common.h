/* common.h -- what unzip and zip share: the screen, the card, the shell. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "ff.h"
#include "miniz.h"
#include "picocalc_shell.h"

#define PATH_MAX_ 260

extern int lines;		/* lines printed since the last "-- more --" */
extern bool quiet_more;		/* q at "-- more --": stop listing */

/* print a line (printf's way) */
void line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* for a listing: after a screenful, wait; false once q is pressed */
bool more(void);
/* wait for a key, then back to the shell */
void finish(void);
/* back to the console after the file picker */
void clear(void);

bool exists(const char *path);
bool is_folder(const char *path);
/* "950B", "195K", "12M" */
void size_text(mz_uint64 bytes, char *out, size_t size);
/* miniz's reader and writer on a FatFs file (the opaque is a FIL *) */
size_t fat_read(void *opaque, mz_uint64 ofs, void *buf, size_t n);
size_t fat_write(void *opaque, mz_uint64 ofs, const void *buf, size_t n);

/* the shell's words for the program called name, read and removed from
   the card; false if the shell didn't start it (or the file is no good) */
bool shell_args(const char *name, picocalc_shell_args_t *args);
/* an option word: -x, or /x in the DOS flavour; its letter in lower case, or 0 */
int option(const picocalc_shell_args_t *args, const char *word);
