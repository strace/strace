/*
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <pthread.h>

static int
logit_(const char *const str)
{
	return !chdir(str);
}

#define prefix "follow-threads."
#define logit(arg) logit_(prefix arg)

static void *
thread_call(void *arg)
{
	pid_t *tid = arg;
	*tid = syscall(SYS_gettid);
	logit("thread");
	return NULL;
}

int
main(void)
{
	logit("start");

	/* The child must not be followed; the pipe confirms it actually ran. */
	int fds[2];
	if (pipe(fds))
		perror_msg_and_fail("pipe");

	pid_t pid = fork();
	if (pid < 0)
		perror_msg_and_fail("fork");
	if (!pid) {
		logit("child");
		char c = 'x';
		if (write(fds[1], &c, 1) != 1)
			perror_msg_and_fail("write");
		_exit(0);
	}
	if (close(fds[1]))
		perror_msg_and_fail("close");

	logit("parent");

	pthread_t thread;
	pid_t tid;
	errno = pthread_create(&thread, NULL, thread_call, &tid);
	if (errno)
		perror_msg_and_fail("pthread_create");
	errno = pthread_join(thread, NULL);
	if (errno)
		perror_msg_and_fail("pthread_join");

	int status;
	if (waitpid(pid, &status, 0) != pid)
		perror_msg_and_fail("waitpid");
	if (status)
		error_msg_and_fail("child exited with status %d", status);

	char c = 0;
	if (read(fds[0], &c, 1) != 1 || c != 'x')
		error_msg_and_fail("child did not reach its marker");

	pid_t ppid = getpid();
	logit("finish");

	printf("%-5d chdir(\"%sstart\")" RVAL_ENOENT
		"%-5d chdir(\"%sparent\")" RVAL_ENOENT
		"%-5d chdir(\"%sthread\")" RVAL_ENOENT
		"%-5d chdir(\"%sfinish\")" RVAL_ENOENT,
		ppid, prefix,
		ppid, prefix,
		tid, prefix,
		ppid, prefix);
	return 0;
}
