/* SPDX-License-Identifier: GPL-3.0-only */
/* See resumesave.h. */
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "resumesave.h"

/* diatom/src/statefile.h's save mark, the state file's last 24 bytes:
 * "DSRM", flags (u32), the save's size (u64), its mtime in seconds (i64),
 * all little-endian, as every device Diatom runs on writes them */
#define MARK_N     24
#define MARK_MAGIC "DSRM"
#define MARK_KNOWN 1u
#define MARK_THERE 2u
/* Diatom's version 2 header, 120 bytes: a file no longer than it and the
 * mark is no state with one */
#define STATE_HEADER 120

static uint64_t le(const unsigned char *p, int bytes)
{
	uint64_t v = 0;

	while (bytes--) v = v << 8 | p[bytes];
	return v;
}

bool rsv_save_changed(const char *state_path, const char *srm_path)
{
	unsigned char m[MARK_N];
	struct stat st, sv;
	uint32_t flags;
	bool there, now;
	ssize_t got;
	int fd;

	if (!state_path || !srm_path || (fd = open(state_path, O_RDONLY | O_CLOEXEC)) < 0) return false;
	if (fstat(fd, &st) || st.st_size < STATE_HEADER + MARK_N) {
		close(fd);
		return false;
	}
	got = pread(fd, m, sizeof m, st.st_size - MARK_N);
	close(fd);
	if (got != (ssize_t)sizeof m || memcmp(m, MARK_MAGIC, 4)) return false;
	flags = (uint32_t)le(m + 4, 4);
	if (!(flags & MARK_KNOWN)) return false;
	there = flags & MARK_THERE;
	now = !stat(srm_path, &sv);
	if (there != now) return true;
	return there && ((uint64_t)sv.st_size != le(m + 8, 8) || (int64_t)sv.st_mtime != (int64_t)le(m + 16, 8));
}
