/*
 * A worker thread forks a child that re-execs this test program.
 * Used by strace-graph.test.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include <errno.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/wait.h>

static void *
thread(void *arg)
{
	pid_t pid = fork();
	if (pid < 0)
		perror_msg_and_fail("fork");
	if (pid == 0) {
		const char *path = arg;
		/* Stay in the test ABI even if system binaries use another. */
		execl(path, "fork-in-thread", "child", (char *) NULL);
		perror_msg_and_fail("execl: %s", path);
	}
	int status;
	if (waitpid(pid, &status, 0) != pid)
		perror_msg_and_fail("waitpid");
	if (status != 0)
		error_msg_and_fail("unexpected child wait status %#x", status);
	return arg;
}

int
main(int argc, char **argv)
{
	if (argc > 1)
		return 0;

	pthread_t t;
	errno = pthread_create(&t, NULL, thread, argv[0]);
	if (errno)
		perror_msg_and_fail("pthread_create");
	errno = pthread_join(t, NULL);
	if (errno)
		perror_msg_and_fail("pthread_join");
	return 0;
}
