/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2021 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"

#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/tcp.h>
#define TEST_NLATTR_MSG_FLAGS (MSG_OOB | MSG_DONTWAIT)
#define TEST_NLATTR_MSG_FLAGS_STR "MSG_OOB|MSG_DONTWAIT"
#include "test_nlattr.h"
#include <linux/inet_diag.h>
#include <linux/rtnetlink.h>
#include <linux/sock_diag.h>

static const char address[] = "10.11.12.13";

static void
init_inet_diag_req(struct nlmsghdr *const nlh, const unsigned int msg_len)
{
	SET_STRUCT(struct nlmsghdr, nlh,
		.nlmsg_len = msg_len,
		.nlmsg_type = TCPDIAG_GETSOCK,
		.nlmsg_flags = NLM_F_REQUEST
	);

	struct inet_diag_req *const req = NLMSG_DATA(nlh);
	SET_STRUCT(struct inet_diag_req, req,
		.idiag_family = AF_INET,
		.idiag_ext = 1 << (INET_DIAG_TOS - 1),
		.idiag_states = 1 << TCP_LAST_ACK,
		.id.idiag_if = ifindex_lo()
	);

	if (!inet_pton(AF_INET, address, req->id.idiag_src) ||
	    !inet_pton(AF_INET, address, req->id.idiag_dst))
		perror_msg_and_skip("inet_pton");
}

static void
print_inet_diag_req(const unsigned int msg_len)
{
	printf("{nlmsg_len=%u, nlmsg_type=TCPDIAG_GETSOCK"
	       ", nlmsg_flags=NLM_F_REQUEST, nlmsg_seq=0, nlmsg_pid=0}"
	       ", {idiag_family=AF_INET, idiag_src_len=0, idiag_dst_len=0"
	       ", idiag_ext=1<<(INET_DIAG_TOS-1)"
	       ", id={idiag_sport=htons(0), idiag_dport=htons(0)"
	       ", idiag_src=inet_addr(\"%s\")"
	       ", idiag_dst=inet_addr(\"%s\")"
	       ", idiag_if=" IFINDEX_LO_STR
	       ", idiag_cookie=[0, 0]}"
	       ", idiag_states=1<<TCP_LAST_ACK, idiag_dbs=0}",
	       msg_len, address, address);
}

int
main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	int fd = create_nl_socket(NETLINK_SOCK_DIAG);
	const unsigned int hdrlen = sizeof(struct inet_diag_req);
	void *nlh0 = midtail_alloc(NLMSG_SPACE(hdrlen), NLA_HDRLEN + 4);

	static char pattern[4096];
	fill_memory_ex(pattern, sizeof(pattern), 'a', 'z' - 'a' + 1);

	char nla_type_str[256];
	sprintf(nla_type_str, "%#x /* INET_DIAG_REQ_??? */",
		INET_DIAG_REQ_PROTOCOL + 1);
	TEST_NLATTR_(fd, nlh0, hdrlen,
		     init_inet_diag_req, print_inet_diag_req,
		     INET_DIAG_REQ_PROTOCOL + 1, nla_type_str,
		     4, pattern, 4,
		     print_quoted_hex(pattern, 4));

	static const struct inet_diag_bc_op nop = {
		.code = INET_DIAG_BC_NOP, .yes = sizeof(nop),
	};
	TEST_NLATTR(fd, nlh0, hdrlen, init_inet_diag_req, print_inet_diag_req,
		    INET_DIAG_REQ_BYTECODE, sizeof(nop), &nop, sizeof(nop),
		    printf("{code=INET_DIAG_BC_NOP, yes=4, no=0}"));
	TEST_NLATTR_EX_(fd, nlh0, hdrlen,
			init_inet_diag_req, print_inet_diag_req,
			INET_DIAG_REQ_BYTECODE, "INET_DIAG_REQ_BYTECODE",
			2 * sizeof(nop), sizeof(nop), &nop, sizeof(nop),
			print_quoted_hex(&nop, sizeof(nop)));

	static const uint32_t proto = IPPROTO_RAW;
	TEST_NLATTR_EX_(fd, nlh0, hdrlen,
			init_inet_diag_req, print_inet_diag_req,
			INET_DIAG_REQ_PROTOCOL, "INET_DIAG_REQ_PROTOCOL",
			sizeof(uint64_t), sizeof(proto), &proto, sizeof(proto),
			print_quoted_hex(&proto, sizeof(proto)));

	puts("+++ exited with 0 +++");
	return 0;
}
