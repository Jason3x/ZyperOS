/* SPDX-License-Identifier: GPL-3.0-only */
/* See card2lib.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card2lib.h"
#include "folderpick.h"
#include "i18n.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

/* MP4's shelf's tag (src/mp4keys.h, which this half does not link) */
#define CARD2_MP4_TAG "MP4"

static unsigned ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000u + (unsigned)(t.tv_nsec / 1000000));
}

/* The bytes of a file, or of a folder and everything in it, its links not
 * followed */
static unsigned long long tree_bytes(const char *path, int depth)
{
	struct stat st;
	unsigned long long sum = 0;
	DIR *d;
	struct dirent *e;

	if (lstat(path, &st) != 0) return 0;
	if (!S_ISDIR(st.st_mode)) return S_ISREG(st.st_mode) ? (unsigned long long)st.st_size : 0;
	if (depth > LIB_DEPTH || !(d = opendir(path))) return 0;
	while ((e = readdir(d))) {
		char sub[LIB_PATH * 2];

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		snprintf(sub, sizeof sub, "%s/%s", path, e->d_name);
		sum += tree_bytes(sub, depth + 1);
	}
	closedir(d);
	return sum;
}

/* What a game's copy is on a card: its own folder, for a game that is a
 * folder (a disc set's, a hooked shelf's), else its file. `file` is the
 * launch path in the system's folder, `dir` the bytes of it that are only
 * folders it is kept in (game_entry.dir). */
static void copy_path(const char *root, const char *folder, const char *file, unsigned dir,
                      char *out, size_t n)
{
	const char *own = file + (dir < strlen(file) ? dir : 0), *slash;

	if (*own == '/') own++;
	slash = strchr(own, '/');
	if (slash)
		snprintf(out, n, "%s/%s/%.*s", root, folder, (int)(slash - file), file);
	else
		snprintf(out, n, "%s/%s/%s", root, folder, file);
}

/* Whether the system card has this game: the same launch path under its
 * folder for the system. A stat, so it needs no shelf; on the exFAT system
 * card in any case, as everything there is. */
static bool on_system_card(const char *sys_roms, const char *sys_folder, const char *file)
{
	char path[LIB_PATH * 3];
	struct stat st;

	snprintf(path, sizeof path, "%s/%s/%s", sys_roms, sys_folder, file);
	return stat(path, &st) == 0;
}

static bool list_push(game_list *l, int *cap, const game_entry *e)
{
	if (l->count == *cap) {
		int more = *cap ? *cap * 2 : 16;
		game_entry *bigger = realloc(l->items, (size_t)more * sizeof *bigger);

		if (!bigger) return false;
		l->items = bigger;
		*cap = more;
	}
	l->items[l->count++] = *e;
	return true;
}

bool card2_listing_read(const systems_cfg *s, const char *sys_roms, const char *root,
                        card2_listing *out)
{
	roms_dirs dirs = { 0 };
	unsigned t0 = ms_now();
	struct stat st;

	memset(out, 0, sizeof *out);
	snprintf(out->root, sizeof out->root, "%s", root);
	if (!s || stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return false;
	roms_dirs_read(root, &dirs);
	for (int i = 0; i < s->count; i++) {
		const system_cfg *sc = &s->systems[i];
		const char *home;
		card2_shelf sh, *grown;
		int keep = 0, cap_both = 0;

		if (!strcmp(sc->core, "port") || !strcmp(sc->tag, CARD2_MP4_TAG) || !sc->home[0]) continue;
		memset(&sh, 0, sizeof sh);
		snprintf(sh.tag, sizeof sh.tag, "%s", sc->tag);
		snprintf(sh.sys_folder, sizeof sh.sys_folder, "%s", sc->folder);
		snprintf(sh.exts, sizeof sh.exts, "%s", sc->exts);
		sh.hooked = lib_shelf_hooked(sc->exts);
		/* ZyperOS's folder as this card spells it: an ext4 card keeps
		 * the case it was given */
		home = roms_dirs_find(&dirs, sc->home);
		lib_folder_choose(root, "card2", root, sc->tag, home ? home : sc->home,
		                  sc->es, sc->exts, &dirs, sh.folder, sizeof sh.folder, &sh.list);
		if (sh.list.count <= 0) {
			lib_free(&sh.list);
			continue;
		}
		/* The games the system card has too, kept apart */
		for (int k = 0; k < sh.list.count; k++) {
			game_entry *e = &sh.list.items[k];

			e->card = 1;
			if (on_system_card(sys_roms, sh.sys_folder, e->file)) {
				unsigned long long *b;
				char path[LIB_PATH * 3];

				if (!list_push(&sh.both, &cap_both, e)) continue;
				b = realloc(sh.both_bytes, (size_t)cap_both * sizeof *b);
				if (!b) { sh.both.count--; continue; }
				sh.both_bytes = b;
				copy_path(root, sh.folder, e->file, e->dir, path, sizeof path);
				sh.both_bytes[sh.both.count - 1] = tree_bytes(path, 0);
				continue;
			}
			if (keep != k) sh.list.items[keep] = *e;
			keep++;
		}
		sh.list.count = keep;
		grown = realloc(out->shelves, (size_t)(out->count + 1) * sizeof *grown);
		if (!grown) {
			lib_free(&sh.list);
			lib_free(&sh.both);
			free(sh.both_bytes);
			continue;
		}
		out->shelves = grown;
		out->shelves[out->count++] = sh;
		out->games += sh.list.count;
		out->both += sh.both.count;
	}
	roms_dirs_free(&dirs);
	out->ms = ms_now() - t0;
	return true;
}

void card2_listing_free(card2_listing *l)
{
	if (!l) return;
	for (int i = 0; i < l->count; i++) {
		lib_free(&l->shelves[i].list);
		lib_free(&l->shelves[i].both);
		free(l->shelves[i].both_bytes);
	}
	free(l->shelves);
	memset(l, 0, sizeof *l);
}

card2_shelf *card2_listing_find(card2_listing *l, const char *tag)
{
	for (int i = 0; l && i < l->count; i++)
		if (!strcmp(l->shelves[i].tag, tag)) return &l->shelves[i];
	return NULL;
}

void card2_listing_both_each(const card2_listing *l, void (*fn)(const card2_both *b, void *ctx),
                             void *ctx)
{
	for (int i = 0; l && i < l->count; i++) {
		const card2_shelf *sh = &l->shelves[i];

		for (int k = 0; k < sh->both.count; k++) {
			const game_entry *e = &sh->both.items[k];
			card2_both b = { sh->tag, l->root, sh->folder, sh->sys_folder, e->file, e->name,
			                 e->dir, sh->hooked, sh->both_bytes[k] };

			fn(&b, ctx);
		}
	}
}

int card2_listing_both_count(const card2_listing *l)
{
	return l ? l->both : 0;
}

static const card2_listing *g_held;

void card2_lib_hold(const card2_listing *l) { g_held = l; }
const card2_listing *card2_lib_held(void) { return g_held; }

void card2_both_each(void (*fn)(const card2_both *b, void *ctx), void *ctx)
{
	card2_listing_both_each(g_held, fn, ctx);
}

void card2_root_shown(const char *root, const char *mount, char *out, size_t n)
{
	size_t m = strlen(mount);
	const char *rest = root;

	if (!strncmp(root, mount, m) && (root[m] == '/' || !root[m])) rest = root + m;
	while (*rest == '/') rest++;
	snprintf(out, n, "%s", rest);
}

const char *card2_card_name(int card)
{
	return T(card ? S_CARD2_SECOND_CARD : S_CARD2_SYSTEM_CARD);
}
