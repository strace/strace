/*
 * Probe syscall numbers beyond the end of strace's syscall table.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "nsyscalls.h"

static void
test_syscall(unsigned long nr)
{
	(void) invoke_syscall(nr);
	printf("syscall_%#lx\n", nr | SYSCALL_BIT);
}

int
main(void)
{
	const unsigned long limit = ARRAY_SIZE(syscallent);
	const unsigned long next_bucket = (limit + 31) & ~31UL;

	test_syscall(limit);
	if (next_bucket > limit + 1)
		test_syscall(next_bucket - 1);
	if (next_bucket > limit)
		test_syscall(next_bucket);
	/* When aligned, limit is already in the first unused bucket. */

	(void) syscallent;	/* workaround for clang bug #33068 */
	return 0;
}
