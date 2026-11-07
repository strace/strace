/*
 * Copyright (c) 2017-2026 The strace developers.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#include "dyxlat.h"

struct dyxlat {
	size_t allocated;
	struct xlat xlat;
};

static struct xlat_data *
dyxlat_data(struct dyxlat *const dyxlat)
{
	/* Unlike a static xlat, dyxlat owns this writable array. */
	return (struct xlat_data *) dyxlat->xlat.data;
}

struct dyxlat *
dyxlat_alloc(const size_t nmemb)
{
	struct dyxlat *const dyxlat = xmalloc(sizeof(*dyxlat));

	dyxlat->allocated = nmemb;
	dyxlat->xlat = (struct xlat) {
		.data = xgrowarray(NULL, &dyxlat->allocated,
				   sizeof(struct xlat_data)),
		.type = XT_NORMAL,
	};

	return dyxlat;
}

void
dyxlat_free(struct dyxlat *const dyxlat)
{
	struct xlat_data *const data = dyxlat_data(dyxlat);

	for (size_t i = 0; i < dyxlat->xlat.size; ++i) {
		free((void *) data[i].str);
		data[i].str = NULL;
	}

	free(data);
	dyxlat->xlat.data = NULL;
	free(dyxlat);
}

const struct xlat *
dyxlat_get(const struct dyxlat *const dyxlat)
{
	return &dyxlat->xlat;
}

static void
dyxlat_append_entry(struct dyxlat *const dyxlat, const uint64_t val,
		    const char *const str, const size_t len)
{
	struct xlat_data *data = dyxlat_data(dyxlat);

	if (dyxlat->xlat.size >= dyxlat->allocated) {
		data = xgrowarray(data, &dyxlat->allocated, sizeof(*data));
		dyxlat->xlat.data = data;
	}

	data[dyxlat->xlat.size].val = val;
	data[dyxlat->xlat.size].str = xstrndup(str, len);
	dyxlat->xlat.size++;
}

void
dyxlat_add_pair(struct dyxlat *const dyxlat, const uint64_t val,
		const char *const str, const size_t len)
{
	struct xlat_data *const data = dyxlat_data(dyxlat);

	for (size_t i = 0; i < dyxlat->xlat.size; ++i) {
		if (data[i].val == val) {
			if (strncmp(data[i].str, str, len) == 0
			    && strlen(data[i].str) <= len)
				return;

			free((void *) data[i].str);
			data[i].str = xstrndup(str, len);
			return;
		}
	}

	dyxlat_append_entry(dyxlat, val, str, len);
}
