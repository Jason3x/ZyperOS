/* SPDX-License-Identifier: GPL-3.0-only */
/* Left Stick as D-pad: see lstick.h. */
#include "lstick.h"

static bool g_off;

bool lstick_on(void) { return !g_off; }
void lstick_set(bool on) { g_off = !on; }

bool lstick_here(const device_profile *p)
{
	return p && p->input.stick[DEV_STICK_L].present;
}

const char *lstick_run_key(const system_cfg *s, bool here, bool on)
{
	return s && s->lstick_dpad && here && on ? "lstick=dpad" : "";
}
