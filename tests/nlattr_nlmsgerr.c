/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2021 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include "test_nlattr.h"

#define NLMSGERR_ATTR_COOKIE 3

static void
init_nlmsgerr(struct nlmsghdr *const nlh, const unsigned int msg_len)
{
	SET_STRUCT(struct nlmsghdr, nlh,
		.nlmsg_len = msg_len,
		.nlmsg_type = NLMSG_ERROR,
		.nlmsg_flags = NLM_F_REQUEST | NLM_F_CAPPED
	);

	struct nlmsgerr *const err = NLMSG_DATA(nlh);
	SET_STRUCT(struct nlmsgerr, err,
		.error = -13,
		.msg = {
			.nlmsg_len = NLMSG_HDRLEN + 4,
			.nlmsg_type = NLMSG_NOOP,
			.nlmsg_flags = NLM_F_REQUEST,
		}
	);
}

static void
print_nlmsgerr(const unsigned int msg_len)
{
	printf("{nlmsg_len=%u, nlmsg_type=NLMSG_ERROR"
	       ", nlmsg_flags=NLM_F_REQUEST|NLM_F_CAPPED"
	       ", nlmsg_seq=0, nlmsg_pid=0}, [{error=-EACCES"
	       ", msg={nlmsg_len=%u, nlmsg_type=NLMSG_NOOP"
	       ", nlmsg_flags=NLM_F_REQUEST, nlmsg_seq=0, nlmsg_pid=0}}",
	       msg_len, NLMSG_HDRLEN + 4);
}

static void
test_extack(int fd, bool capped, const void *attrs, unsigned int attrs_len,
	    const char *attrs_str)
{
	const unsigned int echo_len = capped ? 0 : NLMSG_ALIGN(1);
	const unsigned int msg_len =
		NLMSG_LENGTH(sizeof(struct nlmsgerr) + echo_len + attrs_len);
	struct nlmsghdr *const nlh = tail_alloc(msg_len);
	struct nlmsgerr *const err = NLMSG_DATA(nlh);
	unsigned char *const echo = (void *) (err + 1);

	SET_STRUCT(struct nlmsghdr, nlh,
		.nlmsg_len = msg_len,
		.nlmsg_type = NLMSG_ERROR,
		.nlmsg_flags = NLM_F_ACK_TLVS | (capped ? NLM_F_CAPPED : 0)
	);
	SET_STRUCT(struct nlmsgerr, err,
		.error = -EACCES,
		.msg = {
			.nlmsg_len = NLMSG_HDRLEN + 1,
			.nlmsg_type = NLMSG_NOOP,
			.nlmsg_flags = NLM_F_REQUEST,
		}
	);
	if (!capped) {
		memset(echo, 0, echo_len);
		echo[0] = 0xab;
	}
	memcpy(echo + echo_len, attrs, attrs_len);

	const char *const rc = sprintrc(sendto(fd, nlh, msg_len, MSG_DONTWAIT,
					     NULL, 0));
	printf("sendto(%d, [{nlmsg_len=%u, nlmsg_type=NLMSG_ERROR"
	       ", nlmsg_flags=%sNLM_F_ACK_TLVS, nlmsg_seq=0, nlmsg_pid=0}, "
	       "[{error=-EACCES, msg=%s{nlmsg_len=%u, nlmsg_type=NLMSG_NOOP"
	       ", nlmsg_flags=NLM_F_REQUEST, nlmsg_seq=0, nlmsg_pid=0}%s}, "
	       "%s]], %u, MSG_DONTWAIT, NULL, 0) = %s\n",
	       fd, msg_len, capped ? "NLM_F_CAPPED|" : "", capped ? "" : "[",
	       err->msg.nlmsg_len, capped ? "" : ", \"\\xab\"]", attrs_str,
	       msg_len, rc);
}

int
main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	static const uint8_t cookie[] = { 0xab, 0xfe };

	const int fd = create_nl_socket(NETLINK_SOCK_DIAG);
	const unsigned int hdrlen = sizeof(struct nlmsgerr);
	void *const nlh0 = midtail_alloc(NLMSG_SPACE(hdrlen),
			NLA_HDRLEN + sizeof(cookie));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_nlmsgerr, print_nlmsgerr,
		    NLMSGERR_ATTR_COOKIE,
		    sizeof(cookie), cookie, sizeof(cookie),
		    printf("[%u, %u]", cookie[0], cookie[1]);
		    printf("]"));

	static const struct {
		struct nlattr attr;
		char str[4];
	} ack_msg = {
		.attr = { .nla_len = NLA_HDRLEN + 4,
			  .nla_type = NLMSGERR_ATTR_MSG },
		.str = "bad",
	};
	test_extack(fd, false, &ack_msg, sizeof(ack_msg),
		    "[{nla_len=8, nla_type=NLMSGERR_ATTR_MSG}, \"bad\"]");

	printf("+++ exited with 0 +++\n");
	return 0;
}
