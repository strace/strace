/*
 * Copyright (c) 2017-2026 The strace developers.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#include "dyxlat.h"

struct dyxlat {
	size_t allocated;
	bool bijective;
	struct xlat xlat;
};

static struct xlat_data *
dyxlat_data(struct dyxlat *const dyxlat)
{
	/* Unlike a static xlat, dyxlat owns this writable array. */
	return (struct xlat_data *) dyxlat->xlat.data;
}

struct dyxlat *
dyxlat_alloc(const size_t nmemb, const bool bijective)
{
	struct dyxlat *const dyxlat = xmalloc(sizeof(*dyxlat));

	dyxlat->bijective = bijective;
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

static void
dyxlat_add_pair_non_bijective(struct dyxlat *const dyxlat, const uint64_t val,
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

static void
dyxlat_shrink_by_deleting(struct dyxlat *const dyxlat, const size_t idx)
{
	struct xlat_data *const data = dyxlat_data(dyxlat);

	free((void *) data[idx].str);
	const size_t last = --dyxlat->xlat.size;

	/* Keep the table compact without preserving entry order. */
	if (idx != last)
		data[idx] = data[last];
}

static void
dyxlat_add_pair_bijective(struct dyxlat *const dyxlat, const uint64_t val,
			 const char *const str, const size_t len)
{
	struct xlat_data *const data = dyxlat_data(dyxlat);
	const size_t size = dyxlat->xlat.size;
	/* Match the bounded string that xstrndup would store. */
	const size_t str_len = strnlen(str, len);
	size_t val_idx = size;
	size_t str_idx = size;

	for (size_t i = 0; i < size; ++i) {
		const struct xlat_data *const entry = &data[i];

		if (entry->val == val)
			val_idx = i;

		/*
		 * The input has no NUL within str_len, so a matching prefix
		 * makes the next byte of the stored string safe to check.
		 */
		if (str_idx == size && !strncmp(entry->str, str, str_len)
		    && entry->str[str_len] == '\0')
			str_idx = i;

		/* Each value and each string can occur at most once. */
		if (val_idx != size && str_idx != size)
			break;
	}

	if (str_idx != size) {
		if (val_idx == str_idx)
			return;

		/*
		 * Reuse the matching string. Update its value before deleting
		 * a conflicting entry, since deletion may move it.
		 */
		data[str_idx].val = val;
		if (val_idx != size)
			dyxlat_shrink_by_deleting(dyxlat, val_idx);
	} else if (val_idx != size) {
		/* The input may reference the old string. */
		const char *const copy = xstrndup(str, str_len);
		free((void *) data[val_idx].str);
		data[val_idx].str = copy;
	} else {
		dyxlat_append_entry(dyxlat, val, str, str_len);
	}
}

void
dyxlat_add_pair(struct dyxlat *const dyxlat, const uint64_t val,
		const char *const str, const size_t len)
{
	if (dyxlat->bijective)
		dyxlat_add_pair_bijective(dyxlat, val, str, len);
	else
		dyxlat_add_pair_non_bijective(dyxlat, val, str, len);
}
