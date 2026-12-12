/* SPDX-License-Identifier: GPL-3.0-only */
/* One name for a game's files that differ only in case (src/synccase.h) */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "synccase.h"

bool synccase_clash(const char *root, const char *rel, char *local, size_t ln, char *remote, size_t rn)
{
	char real[1200] = "", dir[1600];
	const char *p = rel;

	if (!root || !rel || !*rel) return false;
	while (*p) {
		size_t l = strcspn(p, "/");
		char want[512], found[512] = "";
		struct dirent *e;
		DIR *d;
		bool exact = false;

		if (l == 0 || l >= sizeof want) return false;
		snprintf(want, sizeof want, "%.*s", (int)l, p);
		snprintf(dir, sizeof dir, "%s%s%s", root, real[0] ? "/" : "", real);
		if (!(d = opendir(dir))) return false;
		while (!exact && (e = readdir(d))) {
			if (!strcmp(e->d_name, want)) exact = true;
			else if (!found[0] && !strcasecmp(e->d_name, want)) snprintf(found, sizeof found, "%s", e->d_name);
		}
		closedir(d);
		if (!exact && !found[0]) return false;
		if (!exact) {
			if (snprintf(local, ln, "%s%s%s", real, real[0] ? "/" : "", found) >= (int)ln ||
			    snprintf(remote, rn, "%s%s%s", real, real[0] ? "/" : "", want) >= (int)rn)
				return false;
			return true;
		}
		if (snprintf(real + strlen(real), sizeof real - strlen(real), "%s%s", real[0] ? "/" : "", want) >=
		    (int)(sizeof real - strlen(real)))
			return false;
		p += l;
		while (*p == '/') p++;
	}
	return false;
}

bool synccase_keep_remote(long long local_time, long long remote_time, const char *local, const char *remote)
{
	if (remote_time != local_time) return remote_time > local_time;
	return strcmp(remote, local) < 0;
}

bool synccase_rename(const char *root, const char *local, const char *remote)
{
	char from[1600], mid[1700], to[1600];

	if (snprintf(from, sizeof from, "%s/%s", root, local) >= (int)sizeof from ||
	    snprintf(mid, sizeof mid, "%s/%s.zyperos-new", root, remote) >= (int)sizeof mid ||
	    snprintf(to, sizeof to, "%s/%s", root, remote) >= (int)sizeof to)
		return false;
	if (rename(from, mid)) return false;
	if (rename(mid, to)) {
		rename(mid, from);
		return false;
	}
	return true;
}
