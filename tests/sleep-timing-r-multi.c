/*
 * Check --relative-timestamps with multiple tracees.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include "scno.h"

#ifdef __NR_nanosleep

# include <stdio.h>
# include <stdlib.h>
# include <time.h>
# include <unistd.h>
# include <sys/wait.h>
# include "kernel_old_timespec.h"

static int
nanosleep_100ms(void)
{
	kernel_old_timespec_t ts = { 0, 100 * 1000 * 1000 };

	return syscall(__NR_nanosleep, (unsigned long) &ts, 0);
}

int
main(int ac, char **av)
{
	int requested_sec;
	int nburst;
	pid_t pid;

	if (ac != 3)
		error_msg_and_fail("expected two operands:"
				   " seconds and burst count");

	requested_sec = atoi(av[1]);
	nburst = atoi(av[2]);

	if (nburst < 1 || nburst > 1000)
		error_msg_and_fail("invalid burst count");
	kernel_old_timespec_t ts = { requested_sec, 0 };

	pid = fork();
	if (pid < 0)
		perror_msg_and_fail("fork");

	if (pid) {
		/* The long sleeper: chdir, then sleep requested_sec. */
		if (!chdir(""))
			error_msg_and_fail("chdir");

		if (syscall(__NR_nanosleep, (unsigned long) &ts, 0))
			perror_msg_and_fail("nanosleep");

		if (chdir("."))
			perror_msg_and_fail("chdir");

		if (wait(NULL) != pid)
			perror_msg_and_fail("wait");

		return 0;
	}

	/*
	 * The short sleeper: print lines in between the first tracee's
	 * lines, resetting a shared --relative-timestamps baseline.
	 */
	for (int i = 0; i < nburst; ++i) {
		if (nanosleep_100ms())
			perror_msg_and_fail("nanosleep");
	}

	return 0;
}
#else

SKIP_MAIN_UNDEFINED("__NR_nanosleep")

#endif
