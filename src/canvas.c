/* SPDX-License-Identifier: GPL-3.0-only */
/* The canvas's width (src/canvas.h) */
#include "canvas.h"

/* A 4:3 handheld's until canvas_init: the 1024 every screen was made in */
int canvas_w = 1024;

int canvas_w_for(int aspect_w, int aspect_h)
{
	return canvasfit_for(aspect_w, aspect_h).w;
}

void canvas_init(const device_profile *p)
{
	canvas_w = p ? canvas_w_for(p->screen.aspect_w, p->screen.aspect_h) : 1024;
}
