/*
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include "kallsyms.h"

#include <string.h>
#include <unistd.h>

int
main(void)
{
	static const struct {
		const char *line;
		unsigned int expected;
	} cases[] = {
		{ .line = "", .expected = 0 },
		{ .line = "00000000 T symbol\n", .expected = 4 },
		{ .line = "0000000000000000 T symbol\n", .expected = 8 },
		{ .line = "abcdefAB\tT symbol\n", .expected = 4 },
		{ .line = "0000000 T symbol\n", .expected = 0 },
		{ .line = "000000000 T symbol\n", .expected = 0 },
		{ .line = "00000000000000000 T symbol\n", .expected = 0 },
		{ .line = "00000000", .expected = 0 },
		{ .line = "00000000x T symbol\n", .expected = 0 },
	};

	if (read_kallsyms_wordsize(NULL))
		error_msg_and_fail("accepted an unavailable kallsyms stream");

	for (size_t i = 0; i < ARRAY_SIZE(cases); ++i) {
		int fds[2];
		if (pipe(fds))
			perror_msg_and_fail("pipe");
		const size_t len = strlen(cases[i].line);
		if (len && write(fds[1], cases[i].line, len) != (ssize_t) len)
			perror_msg_and_fail("prepare kallsyms stream");
		close(fds[1]);
		FILE *fp = fdopen(fds[0], "r");
		if (!fp)
			perror_msg_and_fail("fdopen");
		const unsigned int actual = read_kallsyms_wordsize(fp);
		fclose(fp);
		if (actual != cases[i].expected)
			error_msg_and_fail("case %zu: expected %u, got %u",
					   i, cases[i].expected, actual);
	}
	return 0;
}
