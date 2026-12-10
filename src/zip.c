/* zip -- packs files into a zip file on the PicoCalc's SD card.
 *
 *     zip NAME.zip FILE...      pack the files (* and ? choose several)
 *     zip -r NAME.zip FOLDER    pack the folder, and the folders in it
 *     zip -o NAME.zip FILE...   replace NAME.zip without asking
 *     zip                       choose a file or folder from a list
 *
 * In the shell's DOS flavour the options are /R and /O.  .zip is added to
 * the name if it has no ending of its own.  zip makes a new zip each time:
 * one that's already there is replaced only when you say so.  The zip is
 * written beside its final name and put in its place once it's whole.
 * Names in it are as typed from the current folder (a leading / is
 * dropped), and each file keeps its date.  Brk stops between files.
 *
 * The zip is written with miniz.  MIT licence. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "pico/stdlib.h"
#include "drivers/picocalc.h"
#include "ff.h"
#include "picocalc_shell.h"
#include "miniz.h"
#include "picker.h"
#include "version.h"
#include "common.h"

PICOCALC_SHELL_TAKES_ARGS("zip");

volatile bool user_interrupt = false;	/* the text starter's keyboard driver sets it on Brk */

static mz_zip_archive z;
static FIL zf;
static char zip_path[PATH_MAX_], tmp_path[PATH_MAX_ + 8];
static bool recurse;
static int files, skipped, failed;
static mz_uint64 in_bytes;
static bool stopped;

/* ---- adding ------------------------------------------------------------ */

/* a FAT date and time as a time_t, which miniz turns back into them */
static time_t fat_time(WORD fdate, WORD ftime)
{
	struct tm tm = {
		.tm_year = ((fdate >> 9) & 127) + 80, .tm_mon = ((fdate >> 5) & 15) - 1,
		.tm_mday = fdate & 31, .tm_hour = (ftime >> 11) & 31,
		.tm_min = (ftime >> 5) & 63, .tm_sec = (ftime & 31) * 2, .tm_isdst = -1,
	};
	return mktime(&tm);
}

static bool is_the_zip(const char *path)
{
	return !strcasecmp(path, zip_path) || !strcasecmp(path, tmp_path);
}

static void add_file(const char *path, const char *name, const FILINFO *fi)
{
	static FIL src;
	if (is_the_zip(path)) return;
	if (f_open(&src, path, FA_READ) != FR_OK) { line("can't read %s", name); failed++; return; }
	time_t t = fat_time(fi->fdate, fi->ftime);
	bool ok = mz_zip_writer_add_read_buf_callback(&z, name, fat_read, &src, fi->fsize, &t,
		NULL, 0, MZ_DEFAULT_LEVEL, NULL, 0, NULL, 0);
	f_close(&src);
	if (!ok) {
		mz_zip_error e = mz_zip_get_last_error(&z);
		line("can't add %s (%s)", name, e == MZ_ZIP_FILE_WRITE_FAILED ? "the card may be full" : mz_zip_get_error_string(e));
		failed++;
		return;
	}
	char sz[12];
	size_text(fi->fsize, sz, sizeof sz);
	line("%6s  %s", sz, name);
	files++;
	in_bytes += fi->fsize;
}

/* path is a folder, name its name in the zip (both have room to grow),
   t its date */
static void add_folder(char *path, char *name, time_t t)
{
	size_t pl = strlen(path), nl = strlen(name);
	if (nl && nl + 2 < PATH_MAX_) {
		name[nl] = '/'; name[nl + 1] = 0;
		/* the folder itself, so an empty one comes back too */
		mz_zip_writer_add_mem_ex_v2(&z, name, NULL, 0, NULL, 0, 0, 0, 0, &t, NULL, 0, NULL, 0);
		name[nl] = 0;
	}
	DIR d;
	static FILINFO fi;		/* (each level reads it before going deeper) */
	if (f_opendir(&d, path) != FR_OK) { line("can't read the folder %s", name); failed++; return; }
	while (!stopped && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (user_interrupt) { user_interrupt = false; stopped = true; break; }
		size_t fl = strlen(fi.fname);
		if (pl + fl + 2 >= PATH_MAX_ || nl + fl + 2 >= PATH_MAX_) { line("skipped %s (its name is too long)", fi.fname); skipped++; continue; }
		snprintf(path + pl, PATH_MAX_ - pl, "%s%s", pl > 1 ? "/" : "", fi.fname);
		snprintf(name + nl, PATH_MAX_ - nl, "%s%s", nl ? "/" : "", fi.fname);
		if (fi.fattrib & AM_DIR) {
			if (recurse) add_folder(path, name, fat_time(fi.fdate, fi.ftime));
		} else {
			FILINFO one = fi;
			add_file(path, name, &one);
		}
		path[pl] = 0;
		name[nl] = 0;
	}
	f_closedir(&d);
}

/* one thing to pack: path on the card, name as it goes in the zip */
static void add(const char *path_in, const char *name_in)
{
	static char path[PATH_MAX_], name[PATH_MAX_];
	snprintf(path, sizeof path, "%s", path_in);
	snprintf(name, sizeof name, "%s", name_in);
	if (!strcmp(path, "/")) { name[0] = 0; add_folder(path, name, 0); return; }
	FILINFO fi;
	if (f_stat(path, &fi) != FR_OK) { line("%s isn't there", name); failed++; return; }
	if (fi.fattrib & AM_DIR) {
		if (!recurse) { line("skipped %s (a folder: use -r)", name); skipped++; return; }
		add_folder(path, name, fat_time(fi.fdate, fi.ftime));
	} else {
		add_file(path, name, &fi);
	}
}

/* ---- wildcards --------------------------------------------------------- */

static bool match(const char *p, const char *s)
{
	for (;; p++, s++) {
		if (*p == '*') {
			while (p[1] == '*') p++;
			if (!p[1]) return true;
			for (; *s; s++) if (match(p + 1, s)) return true;
			return false;
		}
		if (!*s) return !*p;
		if (*p != '?' && tolower((unsigned char)*p) != tolower((unsigned char)*s)) return false;
	}
}

/* each entry of path's folder that its last name matches, with name
   (as typed) changed the same way; true if the last name has a wildcard */
static bool add_matching(const char *path, const char *name)
{
	const char *pslash = strrchr(path, '/'), *nslash = strrchr(name, '/');
	const char *pat = pslash + 1;
	if (!strpbrk(pat, "*?")) return false;
	static char dir[PATH_MAX_], p[PATH_MAX_], n[PATH_MAX_];
	snprintf(dir, sizeof dir, "%.*s", (int)(pslash - path), path);
	if (!dir[0]) strcpy(dir, "/");
	int nprefix = nslash ? (int)(nslash - name + 1) : 0;
	DIR d;
	static FILINFO fi;
	int found = 0;
	if (f_opendir(&d, dir) != FR_OK) { line("%.*s isn't there", nprefix, name); failed++; return true; }
	/* the matches are gathered first: adding them reads other folders */
	static char names[64][64];
	int count = 0;
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (!match(pat, fi.fname)) continue;
		if (count < 64 && strlen(fi.fname) < sizeof names[0]) strcpy(names[count++], fi.fname);
		else { line("skipped %s (too many matches)", fi.fname); skipped++; }
	}
	f_closedir(&d);
	for (int i = 0; i < count && !stopped; i++) {
		snprintf(p, sizeof p, "%s%s%s", dir, strcmp(dir, "/") ? "/" : "", names[i]);
		snprintf(n, sizeof n, "%.*s%s", nprefix, name, names[i]);
		add(p, n);
		found++;
	}
	if (!found) { line("nothing matches %s", name); failed++; }
	return true;
}

/* ---- the zip ------------------------------------------------------------ */

static bool start(bool overwrite)
{
	if (exists(zip_path) && !overwrite) {
		printf("%s is there. Replace it? y/n ", zip_path);
		int c;
		do c = getchar(); while (c != 'y' && c != 'Y' && c != 'n' && c != 'N' && c != 0x1b);
		printf("%c\n", c == 0x1b ? 'n' : c);
		lines++;
		if (c != 'y' && c != 'Y') return false;
	}
	snprintf(tmp_path, sizeof tmp_path, "%s.new", zip_path);
	if (f_open(&zf, tmp_path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { line("Can't write %s.", zip_path); return false; }
	memset(&z, 0, sizeof z);
	z.m_pWrite = fat_write;
	z.m_pIO_opaque = &zf;
	if (!mz_zip_writer_init_v2(&z, 0, 0)) { f_close(&zf); f_unlink(tmp_path); line("Can't start the zip."); return false; }
	line("Packing into %s", zip_path);
	return true;
}

static void end(void)
{
	bool ok = files > 0 && !stopped && mz_zip_writer_finalize_archive(&z);
	mz_zip_writer_end(&z);
	FSIZE_t out = f_size(&zf);
	ok = (f_close(&zf) == FR_OK) && ok;
	if (ok) {
		f_unlink(zip_path);
		ok = f_rename(tmp_path, zip_path) == FR_OK;
	}
	if (!ok) f_unlink(tmp_path);
	line("");
	if (stopped) line("Stopped: no zip made.");
	else if (!files) line("Nothing to pack: no zip made.");
	else if (!ok) line("The zip couldn't be finished (is the card full?).");
	else {
		char a[12], b[12];
		size_text(in_bytes, a, sizeof a);
		size_text(out, b, sizeof b);
		int saved = in_bytes ? (int)(100 - (100 * (mz_uint64)out + in_bytes / 2) / in_bytes) : 0;
		line("%d file%s, %s packed into %s", files, files == 1 ? "" : "s", a, b);
		if (saved > 0) line("(%d%% smaller).", saved);
	}
	if (skipped) line("%d skipped.", skipped);
	if (failed) line("%d couldn't be added.", failed);
}

/* ---- the command line --------------------------------------------------- */

static void usage(void)
{
	line("zip " CALCZIP_VERSION ": packs files into a zip");
	line("");
	line("zip NAME.zip FILE...");
	line("   packs the files (* and ? work)");
	line("zip -r NAME.zip FOLDER");
	line("   packs the folder and all in it");
	line("zip -o NAME.zip FILE...");
	line("   replaces NAME.zip without asking");
	line("zip");
	line("   choose a file or folder from a list");
	line("");
	line("In the DOS flavour: /R and /O.");
}

/* name, typed relative to the user's directory, as it goes in the zip */
static void zip_name(const char *full, const char *dir, char *out, size_t size)
{
	size_t dl = strlen(dir);
	if (strcmp(dir, "/") && !strncasecmp(full, dir, dl) && full[dl] == '/') full += dl + 1;
	while (*full == '/') full++;
	snprintf(out, size, "%s", full);
}

static void with_ending(char *path, size_t size)
{
	const char *slash = strrchr(path, '/');
	if (!strchr(slash ? slash : path, '.') && strlen(path) + 4 < size) strcat(path, ".zip");
}

/* pack what the shell's words say, or say why not */
static void run_args(picocalc_shell_args_t *args)
{
	bool overwrite = false, have_zip = false;
	int first = -1;
	for (int i = 0; i < args->argc; i++) {
		const char *w = picocalc_shell_args_word(args, i);
		int o = option(args, w);
		if (o == 'r') recurse = true;
		else if (o == 'o') overwrite = true;
		else if (o == 'h' || o == '?') { usage(); return; }
		else if (o) { line("zip doesn't know %s.", w); line(""); usage(); return; }
		else if (!have_zip) {
			if (!picocalc_shell_args_path(args, w, zip_path, sizeof zip_path)) { line("%s isn't a file name.", w); return; }
			with_ending(zip_path, sizeof zip_path);
			have_zip = true;
		} else if (first < 0) first = i;
	}
	if (!have_zip) { usage(); return; }
	if (first < 0) { line("Which files? zip NAME.zip FILE..."); return; }
	if (!start(overwrite)) return;
	for (int i = first; i < args->argc && !stopped; i++) {
		const char *w = picocalc_shell_args_word(args, i);
		if (option(args, w)) continue;
		static char path[PATH_MAX_], name[PATH_MAX_];
		if (!picocalc_shell_args_path(args, w, path, sizeof path)) { line("%s isn't a file name.", w); failed++; continue; }
		zip_name(path, args->dir, name, sizeof name);
		if (!add_matching(path, name)) add(path, name);
	}
	end();
}

/* ---- the list ----------------------------------------------------------- */

static bool any_file(const char *name) { (void)name; return true; }

/* choose a file or folder: Enter packs a file, Z the one highlighted */
static void pick(const char *start_dir)
{
	static const char *const help[] = { "Z     pack the highlighted file or folder", NULL };
	static const picker_style_t style = {
		.title = "zip: choose what to pack",
		.filter = any_file,
		.noun = "file", .nouns = "files",
		.keys = "zZ", .keys_help = help,
		.keys_footer = "Z: pack",
	};
	static char dir[PICKER_PATH], path[PICKER_PATH], name[PATH_MAX_];
	snprintf(dir, sizeof dir, "%s", start_dir);
	int k = picker_run(&style, dir, NULL, path);
	if (k == 0) return;			/* Esc: straight back */
	if (!strcmp(path, dir) && k != PICKER_CHOSEN) return;	/* ".." */
	recurse = true;
	/* NAME.zip beside it: the file's name without its ending, or the folder's */
	const char *slash = strrchr(path, '/');
	snprintf(name, sizeof name, "%s", slash + 1);
	if (!is_folder(path)) { char *dot = strrchr(name, '.'); if (dot && dot != name) *dot = 0; }
	snprintf(zip_path, sizeof zip_path, "%s%s%s.zip", dir, strcmp(dir, "/") ? "/" : "", name);
	clear();
	if (start(false)) {
		add(path, slash + 1);
		end();
	}
	finish();
}

int main(void)
{
	picocalc_init();
	static picocalc_shell_args_t args;
	if (!shell_args("zip", &args)) pick("/");
	else if (args.argc == 0) pick(args.dir);
	else { run_args(&args); finish(); }
	if (!picocalc_shell_exit()) finish();	/* Esc in the list goes straight back */
	return 0;
}
