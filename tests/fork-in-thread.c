/*
 * A worker thread forks a child that execs /bin/true.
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
		execl("/bin/true", "true", (char *) NULL);
		perror_msg_and_fail("execl");
	}
	if (waitpid(pid, NULL, 0) != pid)
		perror_msg_and_fail("waitpid");
	return arg;
}

int
main(void)
{
	pthread_t t;
	errno = pthread_create(&t, NULL, thread, NULL);
	if (errno)
		perror_msg_and_fail("pthread_create");
	errno = pthread_join(t, NULL);
	if (errno)
		perror_msg_and_fail("pthread_join");
	return 0;
}
