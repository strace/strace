/*
 * Check decoding of sockaddr related arguments of recvfrom syscall.
 *
 * Copyright (c) 2016-2021 Dmitry V. Levin <ldv@strace.io>
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include "scno.h"

#if defined __NR_recvfrom || defined __NR_socketcall

# include <sys/socket.h>
# include <linux/net.h>

# ifndef __NR_recvfrom
#  define __NR_recvfrom -1
# endif

/*
 * The failure cases deliberately pair a NULL buffer with a nonzero length.
 * Let the kernel reject those calls rather than the fortified libc wrapper.
 */
static ssize_t
do_recvfrom(int fd, void *buf, size_t len, int flags, void *addr,
	    socklen_t *addrlen)
{
	return socketcall(__NR_recvfrom, SYS_RECVFROM,
			  fd, (long) buf, len, flags, (long) addr,
			  (long) addrlen);
}

# define TEST_SYSCALL_NAME do_recvfrom
# define TEST_SYSCALL_STR "recvfrom"
# define TEST_SYSCALL_PREPARE send_un()
# define PREFIX_S_ARGS	, recv_buf, 1, 0
# define PREFIX_S_STR	", \"A\", 1, 0"
# define PREFIX_F_ARGS	, 0, 1, 0
# define PREFIX_F_STR	", NULL, 1, 0"
static void send_un(void);
static char recv_buf[1];
# include "sockname.c"

static int cfd;

static void
send_un(void)
{
	if (send(cfd, "A", 1, 0) != 1)
		perror_msg_and_skip("send");
}

int
main(void)
{
	cfd = socket(AF_UNIX, SOCK_STREAM, 0);
	int lfd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (cfd < 0 || lfd < 0)
		perror_msg_and_skip("socket");

	struct sockaddr_un un = {
		.sun_family = AF_UNIX,
		.sun_path = TEST_SOCKET ".send"
	};

	(void) unlink(un.sun_path);
	if (bind(cfd, (const void *) &un, sizeof(un)))
		perror_msg_and_skip("bind");
	(void) unlink(un.sun_path);

	un.sun_path[sizeof(TEST_SOCKET) - 1] = '\0';
	(void) unlink(un.sun_path);

	if (bind(lfd, (const void *) &un, sizeof(un)))
		perror_msg_and_skip("bind");

	if (listen(lfd, 1))
		perror_msg_and_skip("listen");

	if (connect(cfd, (const void *) &un, sizeof(un)))
		perror_msg_and_skip("connect");

	int afd = accept(lfd, 0, 0);
	if (afd < 0)
		perror_msg_and_skip("accept");

	(void) unlink(un.sun_path);

	test_sockname_syscall(afd);

	puts("+++ exited with 0 +++");
	return 0;
}

#else

SKIP_MAIN_UNDEFINED("__NR_recvfrom || __NR_socketcall")

#endif
