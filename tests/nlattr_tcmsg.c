/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"

#include <stdio.h>
#include <stddef.h>
#include "test_nlattr.h"
#include <linux/pkt_sched.h>
#include <linux/rtnetlink.h>

static void
init_tcmsg(struct nlmsghdr *const nlh, const unsigned int msg_len)
{
	SET_STRUCT(struct nlmsghdr, nlh,
		.nlmsg_len = msg_len,
		.nlmsg_type = RTM_GETQDISC,
		.nlmsg_flags = NLM_F_DUMP
	);

	struct tcmsg *const msg = NLMSG_DATA(nlh);
	SET_STRUCT(struct tcmsg, msg,
		.tcm_family = AF_UNIX,
		.tcm_ifindex = ifindex_lo()
	);

}

static void
print_tcmsg(const unsigned int msg_len)
{
	printf("{nlmsg_len=%u, nlmsg_type=RTM_GETQDISC, nlmsg_flags=NLM_F_DUMP"
	       ", nlmsg_seq=0, nlmsg_pid=0}, {tcm_family=AF_UNIX"
	       ", tcm_ifindex=" IFINDEX_LO_STR
	       ", tcm_handle=0, tcm_parent=0, tcm_info=0}",
	       msg_len);
}

int
main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	const int fd = create_nl_socket(NETLINK_ROUTE);
	const unsigned int hdrlen = sizeof(struct tcmsg);
	void *nlh0 = midtail_alloc(NLMSG_SPACE(hdrlen),
				   NLA_HDRLEN + sizeof(struct tc_stats));

	static char pattern[4096];
	fill_memory_ex(pattern, sizeof(pattern), 'a', 'z' - 'a' + 1);

	const unsigned int nla_type = 0xffff & NLA_TYPE_MASK;
	char nla_type_str[256];
	sprintf(nla_type_str, "%#x /* TCA_??? */", nla_type);
	TEST_NLATTR_(fd, nlh0, hdrlen,
		     init_tcmsg, print_tcmsg,
		     nla_type, nla_type_str,
		     4, pattern, 4,
		     print_quoted_hex(pattern, 4));

	static const struct nla_bitfield32 dump_flags = {
		.selector = TCA_DUMP_FLAGS_TERSE,
	};
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen, init_tcmsg, print_tcmsg,
			   TCA_DUMP_FLAGS, pattern, dump_flags,
			   printf("{value=0, selector=TCA_DUMP_FLAGS_TERSE}"));
	TEST_NLATTR_EX_(fd, nlh0, hdrlen, init_tcmsg, print_tcmsg,
			TCA_DUMP_FLAGS, "TCA_DUMP_FLAGS",
			12, sizeof(dump_flags), &dump_flags, sizeof(dump_flags),
			print_quoted_hex(&dump_flags, sizeof(dump_flags)));

	static const struct tc_stats st = {
		.bytes = 0xabcdcdbefeadefac,
		.packets = 0xbcdeaefd,
		.drops = 0xcdedafed,
		.overlimits = 0xdcdbefad,
		.bps = 0xefaebfad,
		.pps = 0xfefbaedb,
		.qlen = 0xabcdefab,
		.backlog = 0xbdeabeab
	};
	char buf[offsetofend(struct tc_stats, backlog)];
	memcpy(buf, &st, sizeof(buf));
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_tcmsg, print_tcmsg,
			   TCA_STATS, pattern, buf,
			   printf("{");
			   PRINT_FIELD_U(st, bytes);
			   printf(", ");
			   PRINT_FIELD_U(st, packets);
			   printf(", ");
			   PRINT_FIELD_U(st, drops);
			   printf(", ");
			   PRINT_FIELD_U(st, overlimits);
			   printf(", ");
			   PRINT_FIELD_U(st, bps);
			   printf(", ");
			   PRINT_FIELD_U(st, pps);
			   printf(", ");
			   PRINT_FIELD_U(st, qlen);
			   printf(", ");
			   PRINT_FIELD_U(st, backlog);
			   printf("}"));

	static const struct tc_estimator est = {
		.interval = 0xcd,
		.ewma_log = 0xab
	};
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_tcmsg, print_tcmsg,
			   TCA_RATE, pattern, est,
			   printf("{");
			   PRINT_FIELD_D(est, interval);
			   printf(", ");
			   PRINT_FIELD_U(est, ewma_log);
			   printf("}"));

	puts("+++ exited with 0 +++");
	return 0;
}
