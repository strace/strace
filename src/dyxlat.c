/*
 * Copyright (c) 2017-2021 The strace developers.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#include "dyxlat.h"

struct dyxlat {
	size_t allocated;
	bool bijective;
	struct xlat xlat;
	struct xlat_data *data;
};

struct dyxlat *
dyxlat_alloc(const size_t nmemb, enum xlat_type type, const bool bijective)
{
	struct dyxlat *const dyxlat = xmalloc(sizeof(*dyxlat));

	dyxlat->bijective = bijective;
	dyxlat->xlat.type = type;
	dyxlat->xlat.size = 0;
	dyxlat->allocated = nmemb;
	dyxlat->xlat.data = dyxlat->data = xgrowarray(NULL, &dyxlat->allocated,
						      sizeof(struct xlat_data));

	return dyxlat;
}

void
dyxlat_free(struct dyxlat *const dyxlat)
{
	for (size_t i = 0; i < dyxlat->xlat.size; ++i) {
		free((void *) dyxlat->data[i].str);
		dyxlat->data[i].str = NULL;
	}

	free(dyxlat->data);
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
	if (dyxlat->xlat.size >= dyxlat->allocated)
		dyxlat->xlat.data = dyxlat->data =
			xgrowarray(dyxlat->data, &dyxlat->allocated,
				   sizeof(struct xlat_data));

	dyxlat->data[dyxlat->xlat.size].val = val;
	dyxlat->data[dyxlat->xlat.size].str = xstrndup(str, len);
	dyxlat->xlat.size++;
}

static void
dyxlat_add_pair_non_bijective(struct dyxlat *const dyxlat, const uint64_t val,
			      const char *const str, const size_t len)
{
	for (size_t i = 0; i < dyxlat->xlat.size; ++i) {
		if (dyxlat->data[i].val == val) {
			if (strncmp(dyxlat->data[i].str, str, len) == 0
			    && strlen(dyxlat->data[i].str) <= len)
				return;

			free((void *) dyxlat->data[i].str);
			dyxlat->data[i].str = xstrndup(str, len);
			return;
		}
	}

	dyxlat_append_entry(dyxlat, val, str, len);
}

static void
dyxlat_shrink_by_deleting(struct dyxlat *const dyxlat, const size_t idx)
{
	free((void *) dyxlat->data[idx].str);
	dyxlat->xlat.size--;
	/*
	 * Fill the vacated slot by moving the last valid entry into it.
	 */
	dyxlat->data[idx] = dyxlat->data[dyxlat->xlat.size];
}

static void
dyxlat_add_pair_bijective(struct dyxlat *const dyxlat, const uint64_t val,
			  const char *const str, const size_t len)
{
	ssize_t val_idx = -1;
	ssize_t str_idx = -1;

	for (size_t i = 0; i < dyxlat->xlat.size; ++i) {
		if (dyxlat->data[i].val == val)
			val_idx = i;
		if (strncmp(dyxlat->data[i].str, str, len) == 0
		    && strlen(dyxlat->data[i].str) <= len)
			str_idx = i;
	}

	/*
	 * If the string already exists in the table:
	 * update its val to the new val.
	 */
	if (str_idx >= 0) {
		if (val_idx == str_idx)
			return;

		dyxlat->data[str_idx].val = val;

		/*
		 * If this val was previously used by another string,
		 * remove that stale entry by moving the last element into its slot.
		 */
		if (val_idx >= 0)
			dyxlat_shrink_by_deleting(dyxlat, val_idx);
		return;
	}

	/*
	 * If val already exists in the table (with a different string):
	 * update its string.
	 */
	if (val_idx >= 0) {
		free((void *) dyxlat->data[val_idx].str);
		dyxlat->data[val_idx].str = xstrndup(str, len);
		return;
	}

	/* Neither val nor str exists: append a new entry */
	dyxlat_append_entry(dyxlat, val, str, len);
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
