/*
 * Check ethtool operation IDs in a received nlctrl message.
 *
 * Copyright (c) 2026 The strace developers.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "netlink.h"
#include <linux/genetlink.h>
#include <linux/ethtool_netlink.h>

int
main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	const int fd = create_nl_socket(NETLINK_GENERIC);
	struct request {
		struct nlmsghdr nlh;
		struct genlmsghdr genl;
		struct nlattr family;
		char name[sizeof(ETHTOOL_GENL_NAME)];
		struct nlattr ops;
		struct nlattr op;
		struct nlattr id;
		uint32_t cmd;
	};
	/*
	 * NEWFAMILY is not a controller request.  The kernel rejects it and
	 * echoes the payload in NLMSG_ERROR, giving recvmsg a fixed operation
	 * list to decode even on kernels without ethtool.
	 */
	static const struct request query = {
		.nlh = { .nlmsg_len = sizeof(query), .nlmsg_type = GENL_ID_CTRL,
			 .nlmsg_flags = NLM_F_REQUEST, .nlmsg_seq = 1 },
		.genl = { .cmd = CTRL_CMD_NEWFAMILY, .version = 2 },
		.family = { .nla_len = NLA_HDRLEN + sizeof(query.name),
			    .nla_type = CTRL_ATTR_FAMILY_NAME },
		.name = ETHTOOL_GENL_NAME,
		.ops = { .nla_len = 3 * NLA_HDRLEN + sizeof(query.cmd),
			 .nla_type = CTRL_ATTR_OPS },
		.op = { .nla_len = 2 * NLA_HDRLEN + sizeof(query.cmd),
			.nla_type = 1 },
		.id = { .nla_len = NLA_HDRLEN + sizeof(query.cmd),
			.nla_type = CTRL_ATTR_OP_ID },
		.cmd = ETHTOOL_MSG_STRSET_GET,
	};
	const struct sockaddr_nl kernel = { .nl_family = AF_NETLINK };
	if (sendto(fd, &query, sizeof(query), 0, (const void *) &kernel,
		   sizeof(kernel)) != sizeof(query))
		perror_msg_and_fail("sendto(CTRL_CMD_NEWFAMILY)");

	struct pollfd pfd = { .fd = fd, .events = POLLIN };
	if (poll(&pfd, 1, 5000) <= 0)
		error_msg_and_fail("No reply to CTRL_CMD_NEWFAMILY");

	struct {
		struct nlmsghdr nlh;
		int32_t error;
		struct request echoed;
	} reply;
	struct sockaddr_nl source;
	struct iovec iov = { .iov_base = &reply, .iov_len = sizeof(reply) };
	struct msghdr msg = {
		.msg_name = &source, .msg_namelen = sizeof(source),
		.msg_iov = &iov, .msg_iovlen = 1,
	};
	const ssize_t len = recvmsg(fd, &msg, MSG_DONTWAIT);
	if (len < 0)
		perror_msg_and_fail("recvmsg(CTRL_CMD_NEWFAMILY)");
	if (len != sizeof(reply) || msg.msg_flags
	    || msg.msg_namelen != sizeof(source) || source.nl_pid
	    || reply.nlh.nlmsg_len != sizeof(reply)
	    || reply.nlh.nlmsg_type != NLMSG_ERROR || reply.nlh.nlmsg_flags
	    || reply.nlh.nlmsg_seq != query.nlh.nlmsg_seq
	    || reply.error != -EOPNOTSUPP
	    || memcmp(&reply.echoed, &query, sizeof(query)))
		error_msg_and_fail("Unexpected CTRL_CMD_NEWFAMILY reply");

	printf("recvmsg(%d, {msg_name={sa_family=AF_NETLINK, nl_pid=0"
	       ", nl_groups=00000000}, msg_namelen=%zu, msg_iov=[{iov_base="
	       "[{nlmsg_len=%zu, nlmsg_type=NLMSG_ERROR, nlmsg_flags=0"
	       ", nlmsg_seq=1, nlmsg_pid=%u}, {error=-EOPNOTSUPP, msg="
	       "[{nlmsg_len=%zu, nlmsg_type=nlctrl, nlmsg_flags=NLM_F_REQUEST"
	       ", nlmsg_seq=1, nlmsg_pid=0}, {cmd=CTRL_CMD_NEWFAMILY"
	       ", version=2}"
	       ", [[{nla_len=%u, nla_type=CTRL_ATTR_FAMILY_NAME}, \"ethtool\"]"
	       ", [{nla_len=%u, nla_type=CTRL_ATTR_OPS}, "
	       "[{nla_len=%u, nla_type=0x1}, "
	       "[{nla_len=%u, nla_type=CTRL_ATTR_OP_ID}, "
	       "ETHTOOL_MSG_STRSET_GET]]]]]}], iov_len=%zu}], msg_iovlen=1"
	       ", msg_controllen=0, msg_flags=0}, MSG_DONTWAIT) = %zd\n",
	       fd, sizeof(source), sizeof(reply), reply.nlh.nlmsg_pid,
	       sizeof(query), query.family.nla_len, query.ops.nla_len,
	       query.op.nla_len, query.id.nla_len, sizeof(reply), len);
	puts("+++ exited with 0 +++");
	return 0;
}
