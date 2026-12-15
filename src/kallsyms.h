/*
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#ifndef STRACE_KALLSYMS_H
# define STRACE_KALLSYMS_H

# include <ctype.h>
# include <stdio.h>

/* /proc/kallsyms prints a native-width pointer, even when it is zeroed. */
static inline unsigned int
read_kallsyms_wordsize(FILE *fp)
{
	if (!fp)
		return 0;

	unsigned int digits = 0;
	int c;
	while (isxdigit(c = fgetc(fp))) {
		if (++digits > 16)
			break;
	}
	return (digits == 8 || digits == 16) && isspace(c) ? digits / 2 : 0;
}

#endif /* !STRACE_KALLSYMS_H */
