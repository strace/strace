/*
 * Invoke a socket syscall, either directly or via __NR_socketcall.
 *
 * Copyright (c) 2016-2018 Dmitry V. Levin <ldv@strace.io>
 * Copyright (c) 2016-2021 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include <errno.h>
#include <unistd.h>
#include "scno.h"

/*
 * Invoke a socket syscall, either directly or via __NR_socketcall.
 * If nr == -1, no direct syscall invocation will be made.
 * Pad unused arguments with zero; the kernel consumes only those it needs.
 */
long
socketcall(const int nr, const int call,
	   long a1, long a2, long a3, long a4, long a5, long a6)
{
	long rc = -1;
	errno = ENOSYS;

#ifdef __NR_socketcall
	static int have_socketcall = -1;

	/* An invalid subcall returns EINVAL without tracing a socket operation. */
	if (have_socketcall < 0) {
		if (syscall(__NR_socketcall, 0L, 0L, 0L, 0L, 0L) < 0
		    && EINVAL == errno) {
			have_socketcall = 1;
		} else {
			have_socketcall = 0;
		}
	}

	if (have_socketcall) {
		const long args[] = { a1, a2, a3, a4, a5, a6 };
		rc = syscall(__NR_socketcall, call, args);
	} else
#endif
	{
		if (nr != -1)
			rc = syscall(nr, a1, a2, a3, a4, a5, a6);
	}

	return rc;
}
