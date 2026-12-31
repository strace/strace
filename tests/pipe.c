/*
 * Check decoding of pipe syscall.
 *
 * Copyright (c) 2015-2016 Dmitry V. Levin <ldv@strace.io>
 * Copyright (c) 2015-2024 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include "arch_defs.h"
#include "scno.h"

#ifdef __NR_pipe

# include <errno.h>
# include <unistd.h>

int
main(void)
{
	(void) close(0);
	(void) close(1);
	TAIL_ALLOC_OBJECT_CONST_ARR(int, fds, 2);

# if HAVE_ARCH_GETRVAL2
	/* The libc wrapper can retrieve both register return values. */
	if (pipe(fds))
		perror_msg_and_fail("pipe");
# else
	/* The libc wrapper may call pipe2 instead of the syscall under test. */
	if (syscall(__NR_pipe, fds)) {
		if (errno == ENOSYS)
			perror_msg_and_skip("pipe");
		perror_msg_and_fail("pipe");
	}
# endif

	return 0;
}

#else

SKIP_MAIN_UNDEFINED("__NR_pipe")

#endif
