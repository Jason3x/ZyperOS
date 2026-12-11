/* SPDX-License-Identifier: GPL-3.0-only */
/* See topbar.h. */
#include "topbar.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "design.h"
#include "home.h"
#include "look.h"
#include "theme.h"
#include "ui.h"

static bool marks_same(const status_marks *a, const status_marks *b)
{
	return a->wifi == b->wifi && a->bt == b->bt && a->batt == b->batt &&
	       a->charging == b->charging && a->held == b->held &&
	       a->blink_off == b->blink_off && a->pct_w == b->pct_w &&
	       !a->num.a == !b->num.a && a->num.adv == b->num.adv && a->num.y == b->num.y &&
	       a->xfer == b->xfer && a->xfer_moving == b->xfer_moving &&
	       a->xfer_pct == b->xfer_pct && a->phones == b->phones &&
	       a->usb == b->usb && a->update == b->update &&
	       a->update_pct == b->update_pct && a->muted == b->muted;
}

/* The marks as a texture: painted by status_marks_render when what they show,
 * the theme or the renderer changes - a minute's clock does not touch it, a
 * blink does, once a second - and blitted every frame at the row's right end.
 * One for the launcher, as the volume bar's is. */
static void marks_blit(SDL_Renderer *r, const status_marks *m, int theme)
{
	/* 302 for every mark at once (a plug waiting, System Update, File
	 * Transfer, the rune, headphones, the fan, the mute switch down and the
	 * battery, seven gaps), the battery's cell grown for its digits (up to
	 * 24 more, where "100" takes 4) and the bolt's room beside it, and the
	 * room of the time left and the gap between them */
	static uint32_t      px[(STATUS_PAD * 2 + 302 + 24 + STATUS_BESIDE + STATUS_PCT_GAP +
	                         STATUS_PCT_MAX) * (STATUS_PAD * 2 + STATUS_ROW)];
	static SDL_Texture  *tex;
	static SDL_Renderer *tex_for;
	static status_marks  painted;
	static int           painted_theme = -1, tw, th;
	static unsigned      painted_gen;
	int w, h, mw = status_marks_width(m);

	if (!mw) return;
	status_marks_size(m, 1.0f, &w, &h);
	if ((size_t)w * h > sizeof px / sizeof px[0]) return;
	if (tex_for != r || w != tw || h != th) {
		if (tex) SDL_DestroyTexture(tex);
		tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
		tex_for = NULL;
		if (!tex) return;
		SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
		tex_for = r;
		tw = w;
		th = h;
		painted_theme = -1;
	}
	/* and again when the look changed under the same theme (look_gen) */
	if (theme != painted_theme || !marks_same(m, &painted) || look_gen() != painted_gen) {
		status_marks_render(px, w, h, w, 1.0f, theme, m);
		SDL_UpdateTexture(tex, NULL, px, w * 4);
		painted = *m;
		painted_theme = theme;
		painted_gen = look_gen();
	}
	SDL_RenderCopy(r, tex, NULL, &(SDL_Rect){ TOPBAR_RIGHT - mw - STATUS_PAD,
	                                          TOPBAR_TOP - STATUS_PAD, w, h });
}

void topbar_song_mark(SDL_Renderer *r, int x, int theme, bool paused)
{
	static uint32_t      px[(STATUS_NOTE + STATUS_PAD * 2) * (STATUS_ROW + STATUS_PAD * 2)];
	static SDL_Texture  *tex;
	static SDL_Renderer *tex_for;
	static int           painted = -1;     /* theme * 2 + paused */
	static unsigned      painted_gen;
	int w, h, want = theme * 2 + (paused ? 1 : 0);

	status_note_size(1.0f, &w, &h);
	if ((size_t)w * h > sizeof px / sizeof px[0]) return;
	if (tex_for != r) {
		if (tex) SDL_DestroyTexture(tex);
		tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
		tex_for = NULL;
		if (!tex) return;
		SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
		tex_for = r;
		painted = -1;
	}
	if (want != painted || look_gen() != painted_gen) {
		status_note_render(px, w, h, w, 1.0f, theme, paused);
		SDL_UpdateTexture(tex, NULL, px, w * 4);
		painted = want;
		painted_gen = look_gen();
	}
	SDL_RenderCopy(r, tex, NULL, &(SDL_Rect){ x - STATUS_PAD, TOPBAR_TOP - STATUS_PAD, w, h });
}

/* The charge's digits for the cell (status_digits): "82", in Lexend
 * SemiBold at **cell**, the largest the cell's height allows (13 units
 * tall), the ink of a 0 on the row's middle. Rendered once a value and kept,
 * as the marks' texture is; false, and no number, when the face will not
 * open or draw. */
static bool cell_digits(int pct, status_digits *d)
{
	static uint8_t       a[64 * 48];
	static status_digits kept;
	static TTF_Font     *kept_face;
	static int           kept_pct = -1;
	TTF_Font *f = ui_face_at(DS_TYPE_CELL, true);
	SDL_Surface *g, *c = NULL;
	int minx, maxx, miny, maxy, adv, w, h, x, y;
	char s[8];
	bool ok = false;

	if (!f) return false;
	if (pct > 100) pct = 100;
	if (pct < 0) pct = 0;
	if (pct == kept_pct && f == kept_face) {
		*d = kept;
		return true;
	}
	kept_pct = -1;
	snprintf(s, sizeof s, "%d", pct);
	if (TTF_GlyphMetrics(f, '0', &minx, &maxx, &miny, &maxy, &adv) != 0 ||
	    TTF_SizeUTF8(f, s, &w, &h) != 0)
		return false;
	g = TTF_RenderUTF8_Blended(f, s, (SDL_Color){ 255, 255, 255, 255 });
	if (g) c = SDL_ConvertSurfaceFormat(g, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(g);
	if (c && (size_t)c->w * c->h <= sizeof a && SDL_LockSurface(c) == 0) {
		for (y = 0; y < c->h; y++)
			for (x = 0; x < c->w; x++)
				a[y * c->w + x] = (uint8_t)(((const uint32_t *)((const uint8_t *)c->pixels +
				                                                 (size_t)y * c->pitch))[x] >> 24);
		SDL_UnlockSurface(c);
		/* The baseline is the face's ascent down the surface, and a 0's
		 * ink stands from miny to maxy over it: that ink's middle on the
		 * row's, to the unit */
		kept = (status_digits){ a, c->w, c->h, w,
		                        (int)floorf(STATUS_ROW / 2.0f - (float)TTF_FontAscent(f) +
		                                    (float)(maxy + miny) / 2.0f + 0.5f) };
		kept_face = f;
		kept_pct = pct;
		*d = kept;
		ok = true;
	}
	SDL_FreeSurface(c);
	return ok;
}

void topbar_draw(SDL_Renderer *r, topbar *t, topbar_drawn *out)
{
	const ds_theme *th = theme_at(t->theme);
	TTF_Font *fb = page_font(PAGE_CHROME);
	int mw;

	memset(out, 0, sizeof *out);
	/* MENU > Battery Icon > Percentage or Both: the charge in the cell */
	t->marks.num = (status_digits){ 0 };
	if (t->num && t->marks.batt >= 0) cell_digits(t->marks.batt, &t->marks.num);
	/* Time Left or Both: room left of the battery for "2h 15m", "On hold" or
	 * "Charged", digits in cells, so 2h 15m to 2h 10m moves only itself */
	t->marks.pct_w = 0;
	if (t->batt && t->batt[0]) {
		out->batt_natural = ui_text_tabular_width(fb, t->batt);
		t->marks.pct_w = out->batt_natural > STATUS_PCT_MAX ? STATUS_PCT_MAX : out->batt_natural;
	}
	marks_blit(r, &t->marks, t->theme);
	out->batt_w = t->marks.batt >= 0 ? status_batt_width(&t->marks) : 0;
	if (t->marks.pct_w > 0) {
		/* The caller's colour, or warning when the battery is low */
		SDL_Color c = status_batt_level(t->marks.batt, t->marks.charging)
		            ? ui_col(th->warning, 255) : t->soft;

		ui_text_tabular(r, fb, t->batt, TOPBAR_RIGHT - out->batt_w - STATUS_PCT_GAP,
		                ui_cap_y(fb, TOPBAR_MID), 1, c);
	}
	mw = status_marks_width(&t->marks);
	out->marks_w = mw;
	out->marks = (SDL_Rect){ TOPBAR_RIGHT - mw, TOPBAR_TOP, mw, STATUS_ROW };
	if (t->clock && t->clock[0]) {
		int w = topbar_clock(r, t->clock, t->theme, 1.0f);

		out->clock = (SDL_Rect){ TOPBAR_CLOCK_X, TOPBAR_TOP, w, STATUS_ROW };
	}
}

int topbar_clock(SDL_Renderer *r, const char *clock, int theme, float k)
{
	TTF_Font *fc = page_font(PAGE_ACTION);

	if (!fc || !clock || !clock[0]) return 0;
	/* Digits in cells, so 9:59 to 10:00 moves nothing but the hour */
	return ui_text_tabular(r, fc, clock, TOPBAR_CLOCK_X, ui_cap_y(fc, TOPBAR_MID), -1,
	                       ui_fade(ui_col(theme_at(theme)->text, 255), k));
}

int topbar_half(const topbar_drawn *d)
{
	const int mid = canvas_w / 2;
	int half = mid, gap = DS_GRID * 3;

	if (d->clock.w && mid - (d->clock.x + d->clock.w + gap) < half)
		half = mid - (d->clock.x + d->clock.w + gap);
	if (d->marks.w && d->marks.x - gap - mid < half)
		half = d->marks.x - gap - mid;
	return half < 0 ? 0 : half;
}
