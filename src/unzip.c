/* unzip -- unpacks a zip file onto the PicoCalc's SD card.
 *
 *     unzip NAME.zip            unpack it into the current folder
 *     unzip NAME.zip -d FOLDER  unpack it into FOLDER (made if need be)
 *     unzip -l NAME.zip         list what's in it
 *     unzip -o NAME.zip         replace files without asking
 *     unzip                     choose a zip from a list of them
 *
 * In the shell's DOS flavour the options are /L, /O and /D.  Folders in the
 * zip are made as they're met.  A file that's already there is replaced
 * only when you say so; each file is written beside its final name first,
 * so a failed write never spoils the one it was to replace.  Names that
 * would climb out of the folder ("..", or a leading /) are skipped.  Brk
 * stops between files.
 *
 * A program the shell runs can't leave its output on the shell's screen, so
 * unzip waits for a key before going back.  The zip is read with miniz.
 * MIT licence. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "pico/stdlib.h"
#include "drivers/picocalc.h"
#include "drivers/lcd.h"
#include "drivers/font.h"
#include "ff.h"
#include "picocalc_shell.h"
#include "miniz.h"
#include "picker.h"
#include "version.h"

PICOCALC_SHELL_TAKES_ARGS("unzip");

volatile bool user_interrupt = false;	/* the text starter's keyboard driver sets it on Brk */

#define PATH_MAX_ 260
#define SCREEN_LINES 30			/* lines before "-- more --" in a listing */

/* ---- the screen ------------------------------------------------------- */

static int lines;			/* printed since the last pause */
static bool quiet_more;			/* q at "-- more --": stop pausing, stop listing */

static void line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void line(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	lines++;
}

/* for a listing: wait after a screenful */
static bool more(void)
{
	if (lines < SCREEN_LINES) return true;
	printf("-- more -- (q stops)");
	int c = getchar();
	printf("\r                    \r");
	lines = 0;
	if (c == 'q' || c == 'Q' || c == 0x1b) { quiet_more = true; return false; }
	return true;
}

static void finish(void)
{
	printf("\nPress a key to go back.");
	getchar();
	if (!picocalc_shell_exit()) {
		printf("\nThe shell isn't on the card. Switch off to leave.");
		for (;;) sleep_ms(1000);
	}
}

/* ---- the card ---------------------------------------------------------- */

static size_t zip_read(void *opaque, mz_uint64 ofs, void *buf, size_t n)
{
	FIL *f = opaque;
	if (f_lseek(f, (FSIZE_t)ofs) != FR_OK) return 0;
	UINT got = 0;
	if (f_read(f, buf, (UINT)n, &got) != FR_OK) return 0;
	return got;
}

static size_t file_write(void *opaque, mz_uint64 ofs, const void *buf, size_t n)
{
	(void)ofs;
	FIL *f = opaque;
	UINT put = 0;
	if (f_write(f, buf, (UINT)n, &put) != FR_OK) return 0;
	return put;
}

/* make each folder along path (not the last name in it) */
static bool make_folders(char *path)
{
	for (char *p = path + 1; *p; p++) {
		if (*p != '/') continue;
		*p = 0;
		FRESULT r = f_mkdir(path);
		*p = '/';
		if (r != FR_OK && r != FR_EXIST) return false;
	}
	return true;
}

static bool exists(const char *path)
{
	FILINFO fi;
	return f_stat(path, &fi) == FR_OK;
}

/* ---- names in the zip -------------------------------------------------- */

/* the entry's name as a path under dest, in out; false if it isn't safe */
static bool out_path(const char *dest, const char *name, char *out, size_t size)
{
	if (name[0] == '/' || name[0] == '\\' || (name[0] && name[1] == ':')) return false;
	size_t n = snprintf(out, size, "%s%s", dest, strcmp(dest, "/") ? "/" : "");
	const char *s = name;
	while (*s) {
		const char *e = s;
		while (*e && *e != '/' && *e != '\\') e++;
		size_t len = (size_t)(e - s);
		if (len == 2 && s[0] == '.' && s[1] == '.') return false;
		if (len && !(len == 1 && s[0] == '.')) {
			if (n + len + 2 >= size) return false;
			for (size_t i = 0; i < len; i++) {
				unsigned char c = (unsigned char)s[i];
				/* characters FAT can't hold in a name */
				out[n++] = (c < 0x20 || strchr("\"*:<>?|", c)) ? '_' : (char)c;
			}
			if (*e) out[n++] = '/';
		}
		s = *e ? e + 1 : e;
	}
	out[n] = 0;
	return n > 0;
}

static void size_text(mz_uint64 b, char *out, size_t size)
{
	if (b < 10000) snprintf(out, size, "%uB", (unsigned)b);
	else if (b < 10000 * 1024ull) snprintf(out, size, "%uK", (unsigned)((b + 512) / 1024));
	else snprintf(out, size, "%uM", (unsigned)((b + 512 * 1024) / (1024 * 1024)));
}

/* ---- the work ---------------------------------------------------------- */

typedef struct {
	bool list, overwrite;
	char zip[PATH_MAX_], dest[PATH_MAX_];
} job_t;

static void list(mz_zip_archive *z)
{
	mz_uint n = mz_zip_reader_get_num_files(z);
	mz_uint64 total = 0;
	int files = 0;
	line("  Size  Name");
	for (mz_uint i = 0; i < n && !quiet_more; i++) {
		mz_zip_archive_file_stat st;
		if (!mz_zip_reader_file_stat(z, i, &st)) continue;
		if (!more()) break;
		char sz[12];
		if (st.m_is_directory) snprintf(sz, sizeof sz, "-");
		else { size_text(st.m_uncomp_size, sz, sizeof sz); total += st.m_uncomp_size; files++; }
		line("%6s  %s%s", sz, st.m_filename, st.m_is_encrypted ? "  (password)" : "");
	}
	char t[12];
	size_text(total, t, sizeof t);
	if (!quiet_more) line("%d file%s (%s)", files, files == 1 ? "" : "s", t);
}

/* ask about replacing a file: 'y', 'n', 'a' (all) or 'q' */
static int ask(const char *path)
{
	printf("Replace %s? y/n, a=all, q=stop ", path);
	for (;;) {
		int c = getchar();
		if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
		if (c == 0x1b) c = 'q';
		if (c == 'y' || c == 'n' || c == 'a' || c == 'q') { printf("%c\n", c); lines++; return c; }
	}
}

static void unpack(mz_zip_archive *z, job_t *j)
{
	static char path[PATH_MAX_], tmp[PATH_MAX_ + 8];
	static FIL out;
	mz_uint n = mz_zip_reader_get_num_files(z);
	int done = 0, skipped = 0, failed = 0;
	line("Unpacking into %s", j->dest);
	mz_uint64 bytes = 0;
	if (strcmp(j->dest, "/")) {
		snprintf(path, sizeof path, "%s/", j->dest);
		if (!make_folders(path)) { line("Can't make the folder %s.", j->dest); return; }
	}
	for (mz_uint i = 0; i < n; i++) {
		if (user_interrupt) { user_interrupt = false; line("Stopped."); break; }
		mz_zip_archive_file_stat st;
		if (!mz_zip_reader_file_stat(z, i, &st)) { failed++; continue; }
		if (!out_path(j->dest, st.m_filename, path, sizeof path)) {
			line("skipped %s (its name leaves the folder)", st.m_filename);
			skipped++;
			continue;
		}
		if (st.m_is_directory) {
			size_t len = strlen(path);
			if (len + 1 < sizeof path) { path[len] = '/'; path[len + 1] = 0; }
			if (!make_folders(path)) { line("can't make %s", path); failed++; }
			continue;
		}
		const char *shown = path + strlen(j->dest) + (strcmp(j->dest, "/") ? 1 : 0);	/* the name under dest */
		if (st.m_is_encrypted) { line("skipped %s (it has a password)", shown); skipped++; continue; }
		if (!st.m_is_supported) { line("skipped %s (packed in a way unzip can't read)", shown); skipped++; continue; }
		if (!make_folders(path)) { line("can't make the folders for %s", shown); failed++; continue; }
		if (exists(path) && !j->overwrite) {
			int c = ask(shown);
			if (c == 'q') { line("Stopped."); break; }
			if (c == 'n') { skipped++; continue; }
			if (c == 'a') j->overwrite = true;
		}
		/* written beside its final name, then put in its place */
		snprintf(tmp, sizeof tmp, "%s.unz", path);
		if (f_open(&out, tmp, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { line("can't write %s", shown); failed++; continue; }
		bool ok = mz_zip_reader_extract_to_callback(z, i, file_write, &out, 0);
		FRESULT closed = f_close(&out);
		if (!ok || closed != FR_OK) {
			f_unlink(tmp);
			mz_zip_error e = mz_zip_get_last_error(z);
			line("can't write %s (%s)", shown,
			     e == MZ_ZIP_FILE_WRITE_FAILED ? "the card may be full" :
			     e == MZ_ZIP_CRC_CHECK_FAILED ? "the zip is damaged" : mz_zip_get_error_string(e));
			failed++;
			continue;
		}
		f_unlink(path);
		if (f_rename(tmp, path) != FR_OK) { f_unlink(tmp); line("can't write %s", shown); failed++; continue; }
		char sz[12];
		size_text(st.m_uncomp_size, sz, sizeof sz);
		line("%6s  %s", sz, shown);
		bytes += st.m_uncomp_size;
		done++;
	}
	char t[12];
	size_text(bytes, t, sizeof t);
	line("");
	line("%d file%s unpacked (%s).", done, done == 1 ? "" : "s", t);
	if (skipped) line("%d skipped.", skipped);
	if (failed) line("%d couldn't be written.", failed);
}

/* ---- the command line -------------------------------------------------- */

static void usage(void)
{
	line("unzip " CALCZIP_VERSION ": unpacks a zip file");
	line("");
	line("unzip NAME.zip");
	line("   unpacks it into this folder");
	line("unzip NAME.zip -d FOLDER");
	line("   unpacks it into FOLDER");
	line("unzip -l NAME.zip");
	line("   lists what's in it");
	line("unzip -o NAME.zip");
	line("   replaces files without asking");
	line("");
	line("In the DOS flavour: /L, /O and /D.");
}

/* what read_args found to do */
enum { ARGS_STOP, ARGS_RUN, ARGS_PICK };

/* the shell's words into job: ARGS_RUN, ARGS_PICK (no words: choose a zip,
   starting in j->dest), or ARGS_STOP (having said why) */
static int read_args(job_t *j)
{
	static char text[PICOCALC_SHELL_ARGS_SIZE];
	FIL f;
	UINT got = 0;
	snprintf(j->dest, sizeof j->dest, "/");
	if (f_open(&f, PICOCALC_SHELL_ARGS_FILE, FA_READ) != FR_OK) return ARGS_PICK;	/* not started by the shell */
	f_read(&f, text, sizeof text, &got);
	f_close(&f);
	f_unlink(PICOCALC_SHELL_ARGS_FILE);

	picocalc_shell_args_t args;
	if (!picocalc_shell_args_parse(text, got, "unzip", &args)) return ARGS_PICK;
	snprintf(j->dest, sizeof j->dest, "%s", args.dir);
	if (args.argc == 0) return ARGS_PICK;
	bool have_zip = false, want_dir = false;
	for (int i = 0; i < args.argc; i++) {
		const char *w = picocalc_shell_args_word(&args, i);
		bool opt = (w[0] == '-' || (args.dos && w[0] == '/')) && w[1] && !w[2];
		if (want_dir) {
			if (!picocalc_shell_args_path(&args, w, j->dest, sizeof j->dest)) { line("%s isn't a folder name.", w); return ARGS_STOP; }
			want_dir = false;
		} else if (opt && (w[1] == 'l' || w[1] == 'L')) {
			j->list = true;
		} else if (opt && (w[1] == 'o' || w[1] == 'O')) {
			j->overwrite = true;
		} else if (opt && (w[1] == 'd' || w[1] == 'D')) {
			want_dir = true;
		} else if (opt && (w[1] == 'h' || w[1] == 'H' || w[1] == '?')) {
			usage();
			return ARGS_STOP;
		} else if (opt) {
			line("unzip doesn't know %s.", w);
			line("");
			usage();
			return ARGS_STOP;
		} else if (!have_zip) {
			if (!picocalc_shell_args_path(&args, w, j->zip, sizeof j->zip)) { line("%s isn't a file name.", w); return ARGS_STOP; }
			have_zip = true;
		} else {
			line("unzip takes one zip file (and -d FOLDER for where).");
			return ARGS_STOP;
		}
	}
	if (want_dir) { line("-d needs a folder after it."); return ARGS_STOP; }
	if (!have_zip) { usage(); return ARGS_STOP; }
	/* "unzip books" finds books.zip, as unzip does on a PC */
	if (!exists(j->zip) && strlen(j->zip) + 4 < sizeof j->zip) {
		char with[PATH_MAX_];
		snprintf(with, sizeof with, "%s.zip", j->zip);
		if (exists(with)) snprintf(j->zip, sizeof j->zip, "%s", with);
	}
	return ARGS_RUN;
}

/* open the zip and list or unpack it */
static void run(job_t *j)
{
	static FIL zf;
	static mz_zip_archive z;
	if (f_open(&zf, j->zip, FA_READ) != FR_OK) {
		line("%s isn't there.", j->zip);
		return;
	}
	memset(&z, 0, sizeof z);
	z.m_pRead = zip_read;
	z.m_pIO_opaque = &zf;
	if (!mz_zip_reader_init(&z, f_size(&zf), 0)) {
		line("%s isn't a zip file, or it's damaged.", j->zip);
	} else {
		if (j->list) list(&z); else unpack(&z, j);
		mz_zip_reader_end(&z);
	}
	f_close(&zf);
}

static bool is_zip(const char *name)
{
	size_t n = strlen(name);
	return n > 4 && !strcasecmp(name + n - 4, ".zip");
}

/* back to the console after the picker: its font, a clear screen */
static void clear(void)
{
	lcd_set_font(&font_8x10);
	lcd_scroll_clear();
	lcd_clear_screen();
	printf("\033[2J\033[H");
	lines = 0;
	quiet_more = false;
}

/* choose a zip from a list: Enter unpacks it beside itself, L lists it */
static void pick(job_t *j)
{
	static const char *const help[] = { "L     list what's in it", NULL };
	static const picker_style_t style = {
		.title = "unzip: choose a zip file",
		.filter = is_zip,
		.noun = "zip file", .nouns = "zip files",
		.keys = "lL", .keys_help = help,
		.keys_footer = "L: list",
	};
	static char dir[PICKER_PATH], path[PICKER_PATH];
	static char start[PICKER_PATH];
	snprintf(dir, sizeof dir, "%s", j->dest);
	for (;;) {
		/* the cursor starts on the first zip, not on ".." */
		start[0] = 0;
		if (picker_load(dir, is_zip) && picker_file_count() > 0)
			snprintf(start, sizeof start, "%s", picker_file_name(0));
		int k = picker_run(&style, dir, start[0] ? start : NULL, path);
		if (k == 0) return;			/* Esc: straight back */
		if (k != PICKER_CHOSEN && picker_on_folder()) continue;
		snprintf(j->zip, sizeof j->zip, "%s", path);
		snprintf(j->dest, sizeof j->dest, "%s", dir);
		j->list = k != PICKER_CHOSEN;
		clear();
		run(j);
		if (!j->list) break;
		printf("\nPress a key for the list.");
		getchar();
		clear();
	}
	finish();
}

int main(void)
{
	picocalc_init();
	static job_t job;
	switch (read_args(&job)) {
	case ARGS_PICK:
		pick(&job);
		break;
	case ARGS_RUN:
		run(&job);
		finish();
		break;
	default:
		finish();
	}
	if (!picocalc_shell_exit()) finish();	/* Esc in the list goes straight back */
	return 0;
}
