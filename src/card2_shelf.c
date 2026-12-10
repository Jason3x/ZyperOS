/* SPDX-License-Identifier: GPL-3.0-only */
/* See card2_shelf.h. */
#include "card2_shelf.h"

#include "card2.h"
#include "card2lib.h"
#include "confirmq.h"
#include "db.h"
#include "ds/glyph.h"
#include "ds/pop.h"
#include "i18n.h"
#include "panel.h"
#include "shelfbuild.h"
#include "storage.h"
#include "uisound.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* What a listing is for, which says what its end says */
typedef enum {
	J_ASK,      /* a card not seen: the question, with its count */
	J_READY,    /* in at the start: "Second card ready: 9 games joined" */
	J_BACK,     /* in again, used before: "Second card back: its games are in" */
	J_QUIET,    /* Use for Games turned on in Storage, which said so */
	J_REREAD,   /* after a Rescan: joined again only if it moved */
} job_why;

/* The listing's thread: one at a time */
static struct {
	SDL_Thread  *t;
	bool         on;          /* begun and not yet taken */
	SDL_atomic_t done;
	job_why      why;
	char         serial[40];
	char         root[LIB_PATH];
	card2_listing got;
	bool         recheck;     /* the state moved while it ran */
} g_job;

/* The library's listing: the card whose games are on the shelves, by its
 * serial; "" for none */
static card2_listing g_lib;
static char g_lib_serial[40];
static bool g_out;            /* its card is out of the slot: its games grey */
static bool g_seen;           /* a second card's games joined since the start */
static bool g_was_away;       /* the slot was empty (or the card unusable) since the start */
static bool g_started, g_reread;
static unsigned g_gen_seen, g_use_seen;
static unsigned g_busy_since;
static bool g_posed_busy;

/* The question, waiting for its pass */
static struct {
	bool due;
	char serial[40];
	card2_listing got;
} g_ask;

static bool mounted(const card2_state *st)
{
	return st->state == CARD2_MOUNTED && st->serial[0];
}

static int job_run(void *unused)
{
	systems_cfg *s = calloc(1, sizeof *s);
	char path[CFG_STR * 2];

	(void)unused;
	snprintf(path, sizeof path, "%s/systems.cfg", P_ROOT);
	if (s && cfg_load_systems(path, s)) {
		/* Each system's folder as the system card's shelf reads it, where
		 * a game the second card has too is looked for */
		shelf_folders_apply(s);
		card2_listing_read(s, P_ROMS, g_job.root, &g_job.got);
	}
	free(s);
	SDL_AtomicSet(&g_job.done, 1);
	return 0;
}

static void job_start(job_why why, const card2_state *st)
{
	if (g_job.on) {
		g_job.recheck = true;
		return;
	}
	memset(&g_job.got, 0, sizeof g_job.got);
	g_job.why = why;
	g_job.recheck = false;
	snprintf(g_job.serial, sizeof g_job.serial, "%s", st->serial);
	card2_games_root(card2_mount_path(), g_job.root, sizeof g_job.root);
	SDL_AtomicSet(&g_job.done, 0);
	g_job.on = true;
	g_job.t = SDL_CreateThread(job_run, "zyperos-card2", NULL);
	if (!g_job.t) job_run(NULL);
}

/* What stops the listing's use of the card before Eject or Flash Drive
 * takes it (card2_let_go): the thread's end waited for. A listing that ends
 * is a read of a directory or two; what it read is thrown away when the
 * state says the card left. */
static void let_go(void)
{
	if (g_job.t) {
		SDL_WaitThread(g_job.t, NULL);
		g_job.t = NULL;
	}
}

static void say(int mark, const char *text)
{
	ds_pop_say(mark, text, plat_now_ms());
	redraw_now();
}

/* The library's listing replaced by `got` (emptied), and the shelves built
 * again with its games; NULL for none, its games leaving */
static void hold(app *a, card2_listing *got, const char *serial)
{
	card2_lib_hold(NULL);
	card2_listing_free(&g_lib);
	g_lib_serial[0] = '\0';
	g_out = false;
	if (got) {
		g_lib = *got;
		memset(got, 0, sizeof *got);
		snprintf(g_lib_serial, sizeof g_lib_serial, "%s", serial);
		card2_lib_hold(&g_lib);
		g_seen = true;
	}
	shelves_card2_rebuild(a);
}

static void state_moved(app *a);
static void pictures_again(app *a);

/* A listing done: joined, asked about, or thrown away when the card it read
 * is no longer the one in */
static void job_take(app *a)
{
	const card2_state *st = card2_now();
	char line[160];
	bool recheck = g_job.recheck;
	int n;

	if (!g_job.on || !SDL_AtomicGet(&g_job.done)) return;
	if (g_job.t) SDL_WaitThread(g_job.t, NULL);
	g_job.t = NULL;
	g_job.on = false;
	fprintf(stderr, "card2: %d games read in %u ms (%d on the system card too) from %s\n",
	        g_job.got.games, g_job.got.ms, g_job.got.both, g_job.root);
	if (!mounted(st) || strcmp(st->serial, g_job.serial)) {
		fprintf(stderr, "card2: the card left while it was read: its games are not joined\n");
		card2_listing_free(&g_job.got);
		state_moved(a);
		return;
	}
	n = g_job.got.games;
	switch (g_job.why) {
	case J_ASK:
		card2_listing_free(&g_ask.got);
		g_ask.got = g_job.got;
		memset(&g_job.got, 0, sizeof g_job.got);
		snprintf(g_ask.serial, sizeof g_ask.serial, "%s", g_job.serial);
		g_ask.due = true;
		break;
	case J_REREAD:
	case J_BACK:
		/* The same card back, or read again: its games as they were, only
		 * no longer grey, unless they moved while it was out */
		if (g_lib_serial[0] && !strcmp(g_lib_serial, g_job.serial) &&
		    card2_listing_digest(&g_lib) == card2_listing_digest(&g_job.got)) {
			card2_listing_free(&g_job.got);
			g_out = false;
			pictures_again(a);
		} else {
			hold(a, &g_job.got, g_job.serial);
		}
		if (g_job.why == J_BACK) say(UI_GLYPH_CARD, T(S_CARD2_POP_BACK));
		break;
	case J_READY:
		hold(a, &g_job.got, g_job.serial);
		snprintf(line, sizeof line, TN(S_CARD2_POP_READY, n), n);
		say(UI_GLYPH_CARD, line);
		break;
	case J_QUIET:
		hold(a, &g_job.got, g_job.serial);
		break;
	}
	{
		static const char *const WHY[] = { "the question asked", "ready", "back", "joined", "read again" };

		fprintf(stderr, "card2: %s, %d games on the shelves\n", WHY[g_job.why], g_lib.games);
	}
	if (recheck) state_moved(a);
}

/* The state cardslot wrote, as it moved */
static void state_moved(app *a)
{
	const card2_state *st = card2_now();

	if (!mounted(st)) {
		/* reading and checking are on their way in; NONE is no cardslot
		 * yet: neither is the slot left empty */
		if (st->state != CARD2_READING && st->state != CARD2_CHECKING && st->state != CARD2_NONE)
			g_was_away = true;
		if (g_ask.due) {
			g_ask.due = false;
			card2_listing_free(&g_ask.got);
		}
		if (g_lib_serial[0] && !g_out) {
			g_out = true;
			fprintf(stderr, "card2: the card is out (state %d): its %d games grey\n", (int)st->state,
			        g_lib.games);
			pictures_again(a);
			say(UI_GLYPH_CARD_OUT, T(S_CARD2_POP_OUT));
		}
		return;
	}
	if (g_job.on) {
		g_job.recheck = true;
		return;
	}
	if (g_lib_serial[0] && strcmp(g_lib_serial, st->serial)) {
		fprintf(stderr, "card2: another card (%s): the last one's games leave\n", st->serial);
		hold(a, NULL, NULL);
	}
	if (g_lib_serial[0]) {
		if (g_out) job_start(J_BACK, st);
		return;
	}
	switch (card2_use(db_dev(), st->serial)) {
	case CARD2_USE_UNASKED:
		job_start(J_ASK, st);
		break;
	case CARD2_USE_ON:
		job_start(g_was_away ? J_BACK : J_READY, st);
		break;
	default:
		fprintf(stderr, "card2: %s in, its games not used (Storage's Use for Games)\n", st->serial);
		break;
	}
}

/* Storage turned the card's Use for Games on or off: it said so itself */
static void use_moved(app *a)
{
	const card2_state *st = card2_now();

	if (!mounted(st)) return;
	if (card2_use(db_dev(), st->serial) == CARD2_USE_ON) {
		if (!g_lib_serial[0]) job_start(J_QUIET, st);
	} else if (g_lib_serial[0]) {
		fprintf(stderr, "card2: Use for Games off: its %d games leave\n", g_lib.games);
		hold(a, NULL, NULL);
	}
}

/* The card's size as Storage heads its page: "256 GB" for a card of a
 * size sold, else to a tenth */
static void size_text(unsigned long long bytes, char *out, size_t n)
{
	unsigned long long sold = st_nominal(bytes);
	char num[32];

	if (sold != bytes || bytes % 1000000000ull == 0) {
		snprintf(num, sizeof num, "%llu", sold / 1000000000ull);
	} else {
		unsigned long long tenths = bytes / 100000000ull + (bytes % 100000000ull >= 50000000ull);

		snprintf(num, sizeof num, "%llu%s%llu", tenths / 10, T(S_MENU_DECIMAL_POINT), tenths % 10);
	}
	snprintf(out, n, T(S_SYSMENU_SIZE_GB), num);
}

void card2_ask_text(unsigned long long bytes, const char *kind, int count, const char *shown,
                    char *out, size_t n)
{
	char size[48], games[160];

	size_text(bytes, size, sizeof size);
	if (shown && shown[0]) snprintf(games, sizeof games, TN(S_CARD2_ASK_GAMES, count), count, shown);
	else snprintf(games, sizeof games, TN(S_CARD2_ASK_GAMES_TOP, count), count);
	cq_text(CQ_CARD2_ASK, out, n, size, kind, games);
}

/* "256 GB · exFAT · 1019 games in roms/." and the question after it */
static void ask_text(const card2_state *st, const card2_listing *l, char *out, size_t n)
{
	char shown[LIB_PATH];

	card2_root_shown(l->root, card2_mount_path(), shown, sizeof shown);
	card2_ask_text(st->size, st->kind[0] ? st->kind : st->fs, l->games + l->both, shown, out, n);
}

static void ask(app *a)
{
	const card2_state *st = card2_now();
	char text[640], line[160];
	int answer;

	g_ask.due = false;
	if (!mounted(st) || strcmp(st->serial, g_ask.serial)) {
		card2_listing_free(&g_ask.got);
		return;
	}
	ask_text(st, &g_ask.got, text, sizeof text);
	answer = confirm_ask_ex(a, CQ_CARD2_ASK, text, NULL, NULL, NULL);
	if (answer == CQ_RIGHT) {
		int n = g_ask.got.games;

		card2_use_set(db_dev(), g_ask.serial, true);
		g_use_seen = card2_use_changes();
		fprintf(stderr, "card2: %s: Add Its Games\n", g_ask.serial);
		card2_follow();
		st = card2_now();
		if (mounted(st) && !strcmp(st->serial, g_ask.serial)) {
			hold(a, &g_ask.got, g_ask.serial);
			snprintf(line, sizeof line, TN(S_CARD2_POP_JOINED, n), n);
			say(UI_GLYPH_CARD, line);
		}
	} else if (answer == CQ_LEFT) {
		card2_use_set(db_dev(), g_ask.serial, false);
		g_use_seen = card2_use_changes();
		fprintf(stderr, "card2: %s: Not Now\n", g_ask.serial);
		say(UI_GLYPH_CARD, T(S_CARD2_POP_NOT_NOW));
	}
	card2_listing_free(&g_ask.got);
}

void card2_shelf_step(app *a)
{
	if (plat_card_slots() <= 1 || !a->running) return;
	if (!g_started) {
		g_started = true;
		card2_on_let_go(let_go);
		card2_watch();
		g_use_seen = card2_use_changes();
		card2_follow();
		g_gen_seen = card2_gen();
		state_moved(a);
	}
	card2_follow();
	job_take(a);
	if (card2_gen() != g_gen_seen) {
		g_gen_seen = card2_gen();
		state_moved(a);
	}
	if (card2_use_changes() != g_use_seen) {
		g_use_seen = card2_use_changes();
		use_moved(a);
	}
	if (g_reread && !g_job.on) {
		const card2_state *st = card2_now();

		g_reread = false;
		if (g_lib_serial[0] && !g_out && mounted(st) && !strcmp(st->serial, g_lib_serial))
			job_start(J_REREAD, st);
	}
	if (g_ask.due && !g_job.on && a->running) ask(a);
}

void card2_shelf_reread(void)
{
	g_reread = true;
}

bool card2_shelf_grey(const game_entry *g)
{
	return g && g->card && g_out;
}

bool card2_shelf_deny(const game_entry *g)
{
	char line[160];

	if (!card2_shelf_grey(g)) return false;
	uisound_play(DS_SOUND_DENY);
	snprintf(line, sizeof line, T(S_CARD2_POP_PUT_BACK), plat_slot2_name());
	say(UI_GLYPH_CARD_OUT, line);
	return true;
}

void card2_grey_surface(SDL_Surface *s)
{
	if (!s || SDL_LockSurface(s) != 0) return;
	for (int y = 0; y < s->h; y++) {
		Uint8 *row = (Uint8 *)s->pixels + (size_t)y * s->pitch;

		for (int x = 0; x < s->w; x++) {
			Uint32 *px = (Uint32 *)(row + (size_t)x * s->format->BytesPerPixel), c;
			Uint8 r, g, b, al, l;

			if (s->format->BytesPerPixel != 4) break;
			c = *px;
			SDL_GetRGBA(c, s->format, &r, &g, &b, &al);
			/* Rec. 601's weights, then at CARD2_GREY_LIGHT of its light */
			l = (Uint8)((r * 77u + g * 150u + b * 29u) / 256u * CARD2_GREY_LIGHT / 100u);
			*px = SDL_MapRGBA(s->format, l, l, l, al);
		}
	}
	SDL_UnlockSurface(s);
}

/* The shelves' pictures made again, grey or not, as the card left or came
 * back: each is made grey as it becomes a texture (card2_grey_surface) */
static void pictures_again(app *a)
{
	free_all_textures(a);
	redraw_now();
}

bool card2_shelf_busy(void)
{
	const card2_state *st = card2_now();
	bool busy;

	if (plat_card_slots() <= 1) return false;
	busy = g_posed_busy || g_job.on || st->state == CARD2_READING || st->state == CARD2_CHECKING;
	if (!busy) g_busy_since = 0;
	else if (!g_busy_since) g_busy_since = plat_now_ms() | 1;
	return busy;
}

int card2_shelf_pulse(unsigned now, unsigned *next)
{
	unsigned t = g_busy_since ? now - g_busy_since : 0;

	*next = 0;
	/* As the calculating dots: a step every STATUS_CARD2_STEP_MS for the
	 * first minute, then standing at full, so a long check does not keep
	 * the screen awake */
	if (!g_busy_since || t >= 60000u) return 0;
	*next = now + STATUS_CARD2_STEP_MS - t % STATUS_CARD2_STEP_MS;
	return (int)(t / STATUS_CARD2_STEP_MS % STATUS_CARD2_STEPS);
}

bool card2_shelf_seen(void)
{
	return plat_card_slots() > 1 && g_seen;
}

/* The system card's files of a listing, sorted in any case, for a lookup
 * of each second card's game */
static int file_cmp(const void *x, const void *y)
{
	return strcasecmp(*(const char *const *)x, *(const char *const *)y);
}

int card2_shelf_join(const system_cfg *sc, game_list *l)
{
	card2_shelf *sh = g_lib_serial[0] ? card2_listing_find(&g_lib, sc->tag) : NULL;
	game_list more = { 0 };
	const char **ours = NULL;
	int n, keep = 0;

	if (!sh || sh->list.count <= 0) return 0;
	more.items = malloc((size_t)sh->list.count * sizeof *more.items);
	if (!more.items) return 0;
	memcpy(more.items, sh->list.items, (size_t)sh->list.count * sizeof *more.items);
	more.count = sh->list.count;
	more.scanned = true;
	/* A game the system card has now that it had not when the second card
	 * was read (copied over since): its copy is the system card's */
	if (l->count > 0 && (ours = malloc((size_t)l->count * sizeof *ours))) {
		for (int k = 0; k < l->count; k++) ours[k] = l->items[k].file;
		qsort(ours, (size_t)l->count, sizeof *ours, file_cmp);
	}
	for (int k = 0; k < more.count; k++) {
		const char *f = more.items[k].file;

		if (ours && bsearch(&f, ours, (size_t)l->count, sizeof *ours, file_cmp)) continue;
		more.items[keep] = more.items[k];
		more.items[keep++].card = 1;
	}
	free(ours);
	more.count = keep;
	/* Titled by its own folder's rows in the library (its key, apart from
	 * the system card's), then one list with the system card's */
	lib_scan_finish(sh->folder, &more);
	n = more.count;
	if (!lib_list_join(l, &more)) return 0;
	return n;
}

void card2_shelf_forget(const char *tag, const char *file)
{
	card2_shelf *sh = card2_listing_find(&g_lib, tag);
	int k;

	if (!sh || (k = lib_find_entry(&sh->list, NULL, 0, file)) < 0) return;
	memmove(&sh->list.items[k], &sh->list.items[k + 1],
	        (size_t)(sh->list.count - k - 1) * sizeof *sh->list.items);
	sh->list.count--;
	g_lib.games--;
}

void card2_shelf_renamed(const char *tag, const char *file, const char *new_file,
                         const char *new_name)
{
	card2_shelf *sh = card2_listing_find(&g_lib, tag);
	int k;

	if (!sh || (k = lib_find_entry(&sh->list, NULL, 0, file)) < 0) return;
	snprintf(sh->list.items[k].file, sizeof sh->list.items[k].file, "%s", new_file);
	snprintf(sh->list.items[k].name, sizeof sh->list.items[k].name, "%s", new_name);
}

const char *game_roms_root(const system_cfg *s, const game_entry *g)
{
	(void)s;
	return card2_game_root(P_ROMS, g && g->card);
}

const char *game_folder(const system_cfg *s, const game_entry *g)
{
	return card2_game_folder(s->tag, s->folder, g && g->card);
}

void card2_shelf_pose(bool seen, bool out, bool busy)
{
	g_seen = seen;
	g_out = out;
	g_posed_busy = busy;
}
