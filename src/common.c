/* common.c -- see common.h.  MIT licence. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "drivers/lcd.h"
#include "drivers/font.h"
#include "common.h"

#define SCREEN_LINES 30

int lines;
bool quiet_more;

void line(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	lines++;
}

bool more(void)
{
	if (lines < SCREEN_LINES) return true;
	printf("-- more -- (q stops)");
	int c = getchar();
	printf("\r                    \r");
	lines = 0;
	if (c == 'q' || c == 'Q' || c == 0x1b) { quiet_more = true; return false; }
	return true;
}

void finish(void)
{
	printf("\nPress a key to go back.");
	getchar();
	if (!picocalc_shell_exit()) {
		printf("\nThe shell isn't on the card. Switch off to leave.");
		for (;;) sleep_ms(1000);
	}
}

void clear(void)
{
	lcd_set_font(&font_8x10);
	lcd_scroll_clear();
	lcd_clear_screen();
	printf("\033[2J\033[H");
	lines = 0;
	quiet_more = false;
}

bool exists(const char *path)
{
	FILINFO fi;
	return f_stat(path, &fi) == FR_OK;
}

bool is_folder(const char *path)
{
	if (!strcmp(path, "/")) return true;
	FILINFO fi;
	return f_stat(path, &fi) == FR_OK && (fi.fattrib & AM_DIR);
}

void size_text(mz_uint64 b, char *out, size_t size)
{
	if (b < 10000) snprintf(out, size, "%uB", (unsigned)b);
	else if (b < 10000 * 1024ull) snprintf(out, size, "%uK", (unsigned)((b + 512) / 1024));
	else snprintf(out, size, "%uM", (unsigned)((b + 512 * 1024) / (1024 * 1024)));
}

size_t fat_read(void *opaque, mz_uint64 ofs, void *buf, size_t n)
{
	FIL *f = opaque;
	if (f_tell(f) != ofs && f_lseek(f, (FSIZE_t)ofs) != FR_OK) return 0;
	UINT got = 0;
	if (f_read(f, buf, (UINT)n, &got) != FR_OK) return 0;
	return got;
}

size_t fat_write(void *opaque, mz_uint64 ofs, const void *buf, size_t n)
{
	FIL *f = opaque;
	if (f_tell(f) != ofs && f_lseek(f, (FSIZE_t)ofs) != FR_OK) return 0;
	UINT put = 0;
	if (f_write(f, buf, (UINT)n, &put) != FR_OK) return 0;
	return put;
}

bool shell_args(const char *name, picocalc_shell_args_t *args)
{
	static char text[PICOCALC_SHELL_ARGS_SIZE];
	FIL f;
	UINT got = 0;
	if (f_open(&f, PICOCALC_SHELL_ARGS_FILE, FA_READ) != FR_OK) return false;
	f_read(&f, text, sizeof text, &got);
	f_close(&f);
	f_unlink(PICOCALC_SHELL_ARGS_FILE);
	return picocalc_shell_args_parse(text, got, name, args);
}

int option(const picocalc_shell_args_t *args, const char *w)
{
	if (!((w[0] == '-' || (args->dos && w[0] == '/')) && w[1] && !w[2])) return 0;
	int c = (unsigned char)w[1];
	return (c >= 'A' && c <= 'Z') ? c + 'a' - 'A' : c;
}
