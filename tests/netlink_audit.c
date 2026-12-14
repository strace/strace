/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2021 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include "pidns.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <linux/audit.h>
#include "netlink.h"

static void
test_nlmsg_type(const int fd, const uint16_t type, const char *const name,
		const bool use_sender_pid)
{
	PIDNS_TEST_INIT;

	/* Fetch the PID in the process that actually sends the message. */
	const uint32_t portid =
		use_sender_pid ? (uint32_t) getpid() : UINT32_MAX;
	long rc;
	struct nlmsghdr nlh = {
		.nlmsg_len = sizeof(nlh),
		.nlmsg_type = type,
		.nlmsg_flags = NLM_F_REQUEST,
		.nlmsg_pid = portid,
	};

	rc = sendto(fd, &nlh, sizeof(nlh), MSG_OOB | MSG_DONTWAIT, NULL, 0);
	pidns_print_leader();
	printf("sendto(%d, {nlmsg_len=%u, nlmsg_type=%s"
	       ", nlmsg_flags=NLM_F_REQUEST, nlmsg_seq=0, nlmsg_pid=%u}"
	       ", %u, MSG_OOB|MSG_DONTWAIT, NULL, 0) = %s\n",
	       fd, nlh.nlmsg_len, name, nlh.nlmsg_pid,
	       (unsigned) sizeof(nlh), sprintrc(rc));
}

int main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	int fd = create_nl_socket(NETLINK_AUDIT);

	test_nlmsg_type(fd, ARG_STR(AUDIT_GET), true);
	test_nlmsg_type(fd, ARG_STR(AUDIT_FSOPEN), false);

	pidns_print_leader();
	printf("+++ exited with 0 +++\n");

	return 0;
}
