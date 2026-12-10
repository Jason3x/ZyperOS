/* SPDX-License-Identifier: GPL-3.0-only */
/* The second card's games (DESIGN.md "A second card"): on a handheld with a
 * second card slot (plat_card_slots() > 1), the games of the card in it, read
 * while cardslot has it mounted (src/card2.h) and its Use for Games is on,
 * join the shelves as one library with the system card's.
 *
 * THE CARD AS IT IS. A second card often comes from another firmware, with
 * its own tree: its games root is its "roms" or "Roms" folder in any case,
 * else its top (card2_games_root). Each system's folder there is chosen by
 * the shelves' own rule (src/folderpick.h): ZyperOS's folder while it has
 * games, else the EmulationStation folder with the most (ROCKNIX's "gba").
 * Nothing on it is moved or renamed.
 *
 * THE SAME GAME ON BOTH CARDS (the same system, the same launch path under
 * each card's folder for it) is listed once: the system card's copy, which
 * plays, whose saves, states, title and play time are the game's. The second
 * card's copy is kept apart, in `both`: MENU > System > Storage offers to
 * delete it ("Games on Both Cards"), and the shelf never shows it.
 *
 * This half reads and compares: no SDL, no shelf. card2_listing_read runs on
 * any thread (the library's listing thread, Storage's walk), and
 * tools/card2lib-check.c links it with src/folderpick.c, src/library.c,
 * src/config.c, src/db.c and the strings (card2_card_name). */
#ifndef ZYPEROS_CARD2LIB_H
#define ZYPEROS_CARD2LIB_H

#include "card2.h"
#include "config.h"
#include "library.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One system's games on the second card */
typedef struct {
	char tag[16];
	/* Its folder on the second card, under the games root ("gba"), as the
	 * card spells it; and the system card's for the same system, the one
	 * its shelf reads there (systems.cfg's folder after the choice) */
	char folder[LIB_NAME];
	char sys_folder[CFG_STR];
	char exts[CFG_STR];
	bool hooked;            /* its games are folders (lib_shelf_hooked) */
	/* What joins the shelf: a listing (lib_scan_listing), each entry's
	 * `card` 1, the copies the system card also has taken out */
	game_list list;
	/* Those copies, the second card's, never on a shelf; and each one's
	 * size on the second card (its file, or a game that is a folder whole) */
	game_list both;
	unsigned long long *both_bytes;
} card2_shelf;

typedef struct {
	char root[LIB_PATH];    /* the games root read: "/mnt/SDCARD2/roms" */
	card2_shelf *shelves;   /* the systems with a game there, in systems.cfg's order */
	int count;
	int games;              /* on the shelves, the both copies not counted */
	int both;               /* the copies the system card also has */
	unsigned ms;            /* how long the read took */
} card2_listing;

/* Read the second card's games root `root` (card2_games_root) for every
 * system of `s` but the Ports shelf and MP4's, which stay on the system card.
 * `s` is systems.cfg with each system's folder the one its shelf reads on
 * the system card (shelf_folders_apply); `sys_roms` is the system card's
 * games root (P_ROMS), where a game the second card has too is looked for.
 * False when the root cannot be read; `out` is then empty. */
bool card2_listing_read(const systems_cfg *s, const char *sys_roms, const char *root,
                        card2_listing *out);
void card2_listing_free(card2_listing *l);
/* A listing's fingerprint: its systems, their folders, and their games and
 * the copies the system card has too, in any order. The same card read
 * again after it was out says whether its games moved meanwhile. */
uint64_t card2_listing_digest(const card2_listing *l);
/* The shelf of system `tag` in it, or NULL */
card2_shelf *card2_listing_find(card2_listing *l, const char *tag);

/* A game on both cards: the second card's copy, which Storage may delete
 * (src/gamedel.h's rules: its file, or its own folder for a game that is a
 * folder); the system card's stays */
typedef struct {
	const char *tag;
	const char *root;        /* the second card's games root */
	const char *folder;      /* its folder there */
	const char *sys_folder;  /* the system card's folder for the system */
	const char *file;        /* the launch path under each folder */
	const char *name;        /* the stem: art and identity */
	unsigned dir;            /* game_entry.dir: the folders it is only kept in */
	bool hooked;
	unsigned long long bytes; /* the second card's copy */
} card2_both;

void card2_listing_both_each(const card2_listing *l, void (*fn)(const card2_both *b, void *ctx),
                             void *ctx);
int card2_listing_both_count(const card2_listing *l);

/* The same, of the listing the library holds now (the shelves' last read of
 * the second card), on the main thread: none while its Use for Games is off
 * or no second card was read. card2_lib_hold gives the library's listing
 * (NULL: none), which it keeps until the next. */
void card2_both_each(void (*fn)(const card2_both *b, void *ctx), void *ctx);
void card2_lib_hold(const card2_listing *l);
const card2_listing *card2_lib_held(void);

/* The games root as a person reads it, from the card's mount: "roms" for
 * "/mnt/SDCARD2/roms", "" when the games are at the card's top. The
 * question's "1,019 games in roms/", Storage's "212 games · roms/psx". */
void card2_root_shown(const char *root, const char *mount, char *out, size_t n);

/* Where a game of the shelves is, by its card (game_entry.card): its games
 * root, `sys_roms` (P_ROMS) for the system card's, the second card's for
 * its (the library's listing's, card2_lib_hold); and its folder there,
 * `sys_folder` (the system's, systems.cfg's) on the system card, the one its
 * system's shelf reads on the second card. src/card2_shelf.h's
 * game_roms_root and game_folder ask these for a shelf's game. */
const char *card2_game_root(const char *sys_roms, int card);
const char *card2_game_folder(const char *tag, const char *sys_folder, int card);

/* cardslot's state as the launcher last read it (src/card2.h), followed in
 * one place: card2_follow takes card2_changed's news and reads the file
 * again when it moved, true then. Every loop that follows the card calls it
 * (the shelf's, Storage's): card2_changed's news are taken once, by
 * whichever asks first, so none calls card2_changed itself. card2_gen
 * counts the reads that changed what it says, so a part can tell it moved
 * while another loop ran. */
bool card2_follow(void);
const card2_state *card2_now(void);
unsigned card2_gen(void);

/* A card's name in the language that is on: 0 "System Card", 1 "Second
 * Card" (res/strings/card2.txt, GLOSSARY.md) */
const char *card2_card_name(int card);

#endif
