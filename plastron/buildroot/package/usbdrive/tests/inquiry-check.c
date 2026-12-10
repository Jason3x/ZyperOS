/* SPDX-License-Identifier: GPL-3.0-or-later */
/* What the drive tells a computer it is (src/inquiry.h), as the kernel
 * answers INQUIRY with it: f_mass_storage's fsg_store_inquiry_string keeps
 * the string padded to 28 characters ("%-28s"), and do_inquiry sends its
 * first 8 as the vendor, the next 16 as the product, the last 4 as the
 * revision. The vendor must be ZyperOS, which ZyperOS Installer knows a
 * Flash Drive by, and the product whole: a longer string runs into the
 * revision and the computer shows it cut. */
#include <stdio.h>
#include <string.h>

#include "../src/inquiry.h"

static int fails;

#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

/* A field of the answer, its padding off, as a computer shows it */
static void field(const char *answer, int at, int len, char *out)
{
	memcpy(out, answer + at, (size_t)len);
	out[len] = 0;
	for (int i = len - 1; i >= 0 && out[i] == ' '; i--) out[i] = 0;
}

int main(void)
{
	/* INQUIRY_STRING_LEN, 8 + 16 + 4 + 1 */
	char kept[29], vendor[9], product[17], revision[5];

	/* As fsg_store_inquiry_string takes what usbdrive writes */
	snprintf(kept, sizeof kept, "%-28s", INQUIRY);
	field(kept, 0, 8, vendor);
	field(kept, 8, 16, product);
	field(kept, 24, 4, revision);
	CHECK(strlen(INQUIRY) <= 24, "\"%s\" is %zu characters: past 24 it runs into the revision", INQUIRY,
	      strlen(INQUIRY));
	CHECK(!strcmp(vendor, INQUIRY_VENDOR), "the vendor is \"%s\", not \"%s\" (ZyperOS Installer's FLASH_DRIVE_VENDOR)",
	      vendor, INQUIRY_VENDOR);
	CHECK(!strcmp(INQUIRY_VENDOR, "ZyperOS"), "the vendor ZyperOS Installer knows is ZyperOS, not \"%s\"",
	      INQUIRY_VENDOR);
	CHECK(!strcmp(product, INQUIRY_PRODUCT), "the product is \"%s\", not \"%s\"", product, INQUIRY_PRODUCT);
	CHECK(!revision[0], "the revision is \"%s\": the product was cut", revision);
	if (fails) return 1;
	printf("usbdrive inquiry: vendor \"%s\", product \"%s\", as a computer reads them\n", vendor, product);
	return 0;
}
