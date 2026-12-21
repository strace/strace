/*
 * Copyright (c) 2017, 2018 Chen Jingpiao <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#define TEST_NETLINK_MSG_FLAGS (MSG_OOB | MSG_DONTWAIT)
#define TEST_NETLINK_MSG_FLAGS_STR "MSG_OOB|MSG_DONTWAIT"
#include "test_netlink.h"
#include <linux/netfilter/nfnetlink.h>
#include <linux/netfilter/nfnetlink_queue.h>
#include <linux/netfilter/nf_tables.h>

static void print_nf_type(unsigned int type);

static void
test_nlmsg_type(const int fd)
{
	static const uint16_t types[] = {
		NFNL_MSG_BATCH_BEGIN, NFNL_SUBSYS_CTNETLINK << 8 | 0xff, 0xffff,
	};
	struct nlmsghdr nlh = {
		.nlmsg_len = sizeof(nlh),
		.nlmsg_flags = NLM_F_REQUEST,
	};

	for (size_t i = 0; i < ARRAY_SIZE(types); ++i) {
		nlh.nlmsg_type = types[i];
		const long rc = sendto(fd, &nlh, sizeof(nlh),
				       TEST_NETLINK_MSG_FLAGS, NULL, 0);
		printf("sendto(%d, {nlmsg_len=%u, nlmsg_type=", fd,
		       nlh.nlmsg_len);
		print_nf_type(nlh.nlmsg_type);
		printf(", nlmsg_flags=" XLAT_FMT
		       ", nlmsg_seq=0, nlmsg_pid=0}, %u, " XLAT_FMT
		       ", NULL, 0) = %s\n",
		       XLAT_ARGS(NLM_F_REQUEST), nlh.nlmsg_len,
		       XLAT_SEL(TEST_NETLINK_MSG_FLAGS,
				TEST_NETLINK_MSG_FLAGS_STR), sprintrc(rc));
	}
}

static void
test_nlmsg_done(const int fd)
{
	const int num = 0xabcdefad;
	void *const nlh0 = midtail_alloc(NLMSG_HDRLEN, sizeof(num));
	char type[64];
	snprintf(type, sizeof(type), XLAT_FMT, XLAT_ARGS(NLMSG_DONE));

	TEST_NETLINK_(fd, nlh0, NLMSG_DONE, type,
		      NLM_F_REQUEST, XLAT_STR(NLM_F_REQUEST),
		      sizeof(num), &num, sizeof(num),
		      printf("{error=%d}", num));
}

static void
print_nf_type(const unsigned int type)
{
	if (type == NFNL_MSG_BATCH_BEGIN) {
		printf(XLAT_FMT, XLAT_ARGS(NFNL_MSG_BATCH_BEGIN));
	} else if (type == NFNL_MSG_BATCH_END) {
		printf(XLAT_FMT, XLAT_ARGS(NFNL_MSG_BATCH_END));
	} else if (type == (NFNL_SUBSYS_CTNETLINK << 8 | 0xff)) {
		printf(XLAT_FMT "<<8|" XLAT_UNKNOWN_FMT("0xff",
						       "IPCTNL_MSG_CT_???"),
		       XLAT_ARGS(NFNL_SUBSYS_CTNETLINK));
	} else if (type == 0xffff) {
		fputs(XLAT_UNKNOWN_FMT("0xff", "NFNL_SUBSYS_???") "<<8|0xff",
		      stdout);
	} else if (type == (NFNL_SUBSYS_NFTABLES << 8 | 0xff)) {
		printf(XLAT_FMT "<<8|" XLAT_UNKNOWN_FMT("0xff", "NFT_MSG_???"),
		       XLAT_ARGS(NFNL_SUBSYS_NFTABLES));
	} else if (type == (NFNL_SUBSYS_QUEUE << 8 | NFQNL_MSG_PACKET)) {
		printf(XLAT_FMT "<<8|" XLAT_FMT,
		       XLAT_ARGS(NFNL_SUBSYS_QUEUE),
		       XLAT_ARGS(NFQNL_MSG_PACKET));
	} else {
		printf(XLAT_FMT "<<8|" XLAT_FMT,
		       XLAT_ARGS(NFNL_SUBSYS_NFTABLES),
		       XLAT_ARGS(NFT_MSG_NEWTABLE));
	}
}

static void
test_nfgenmsg(const int fd)
{
	enum { NFT_TYPE = NFNL_SUBSYS_NFTABLES << 8 | NFT_MSG_NEWTABLE };
	enum { GENID = 0x12345678 };
	static const struct nlattr unknown = {
		.nla_len = NLA_HDRLEN,
		.nla_type = 0x0bcd,
	};
	static const struct nlattr genid = {
		.nla_len = NLA_HDRLEN + sizeof(uint32_t),
		.nla_type = NFNL_BATCH_GENID,
	};
	const struct {
		uint16_t type, flags, res_id;
		const char *name;
		const struct nlattr *attr;
		unsigned int attr_size;
	} cases[] = {
		{ .type = NFT_TYPE, .res_id = htons(NFNL_SUBSYS_NFTABLES) },
		{ .type = NFT_TYPE, .flags = NLM_F_REQUEST,
		  .res_id = NFNL_SUBSYS_NFTABLES },
		{ .type = NFNL_SUBSYS_QUEUE << 8 | NFQNL_MSG_PACKET,
		  .res_id = htons(NFNL_SUBSYS_QUEUE) },
		{ .type = NFNL_SUBSYS_NFTABLES << 8 | 0xff,
		  .flags = NLM_F_REQUEST, .res_id = htons(NFNL_SUBSYS_NFTABLES),
		  .attr = &unknown, .attr_size = NLA_HDRLEN },
		{ .type = NFNL_MSG_BATCH_BEGIN, .flags = NLM_F_REQUEST,
		  .res_id = htons(NFNL_SUBSYS_NFTABLES),
		  .name = "htons(NFNL_SUBSYS_NFTABLES)",
		  .attr = &genid, .attr_size = genid.nla_len },
		{ .type = NFNL_MSG_BATCH_BEGIN, .flags = NLM_F_REQUEST,
		  .res_id = NFNL_SUBSYS_NFTABLES,
		  .name = htons(NFNL_SUBSYS_NFTABLES) == NFNL_SUBSYS_NFTABLES
			  ? "htons(NFNL_SUBSYS_NFTABLES)"
			  : "NFNL_SUBSYS_NFTABLES" },
		{ .type = NFNL_MSG_BATCH_BEGIN, .flags = NLM_F_REQUEST,
		  .res_id = htons(NFNL_SUBSYS_CTNETLINK),
		  .name = "htons(NFNL_SUBSYS_CTNETLINK)" },
		{ .type = NFNL_MSG_BATCH_BEGIN, .flags = NLM_F_REQUEST,
		  .res_id = htons(0xabcd),
		  .attr = &unknown, .attr_size = NLA_HDRLEN },
		{ .type = NFNL_MSG_BATCH_BEGIN, .flags = NLM_F_REQUEST,
		  .res_id = htons(0xabcd),
		  .attr = &genid, .attr_size = genid.nla_len - 1 },
		{ .type = NFNL_MSG_BATCH_END, .flags = NLM_F_REQUEST,
		  .res_id = htons(NFNL_SUBSYS_NFTABLES),
		  .attr = &genid, .attr_size = genid.nla_len },
	};
	struct {
		struct nlmsghdr nlh;
		struct nfgenmsg nfg;
		struct {
			struct nlattr nla;
			uint32_t value;
		} attr;
	} msg = { .attr.value = htonl(GENID) };

	for (size_t i = 0; i < ARRAY_SIZE(cases); ++i) {
		const struct nlattr *const nla = cases[i].attr;
		const unsigned int attr_size = cases[i].attr_size;
		const unsigned int len =
			NLMSG_SPACE(sizeof(msg.nfg)) + attr_size;
		msg.nlh = (struct nlmsghdr) {
			.nlmsg_len = len,
			.nlmsg_type = cases[i].type,
			.nlmsg_flags = cases[i].flags,
		};
		msg.nfg = (struct nfgenmsg) {
			.nfgen_family = AF_UNIX,
			.version = NFNETLINK_V0,
			.res_id = cases[i].res_id,
		};
		if (nla)
			msg.attr.nla = *nla;

		const long rc = sendto(fd, &msg, len, TEST_NETLINK_MSG_FLAGS,
				       NULL, 0);
		printf("sendto(%d, [{nlmsg_len=%u, nlmsg_type=", fd, len);
		print_nf_type(cases[i].type);
		printf(", nlmsg_flags=");
		if (cases[i].flags)
			printf(XLAT_FMT, XLAT_ARGS(NLM_F_REQUEST));
		else
			printf("0");
		printf(", nlmsg_seq=0, nlmsg_pid=0}, {nfgen_family=" XLAT_FMT
		       ", version=" XLAT_FMT ", res_id=",
		       XLAT_ARGS(AF_UNIX), XLAT_ARGS(NFNETLINK_V0));
		if (cases[i].name)
			printf(XLAT_FMT,
			       XLAT_SEL(cases[i].res_id, cases[i].name));
		else
			printf("htons(%u)", ntohs(cases[i].res_id));
		printf("}");
		if (nla) {
			printf(", ");
			if (cases[i].type == NFNL_MSG_BATCH_END) {
				print_quoted_hex(&msg.attr, attr_size);
			} else if (nla == &genid) {
				printf("[{nla_len=%u, nla_type=" XLAT_FMT "}, ",
				       nla->nla_len,
				       XLAT_ARGS(NFNL_BATCH_GENID));
				if (attr_size == genid.nla_len)
					printf("htonl(%u)", GENID);
				else
					print_quoted_hex(&msg.attr.value,
							attr_size - NLA_HDRLEN);
				printf("]");
			} else if (cases[i].type == NFNL_MSG_BATCH_BEGIN) {
				printf("{nla_len=%u, nla_type="
				       XLAT_UNKNOWN_FMT("0xbcd",
							"NFNL_BATCH_???")
				       "}", nla->nla_len);
			} else {
				printf("{nla_len=%u, nla_type=%#x}",
				       nla->nla_len, nla->nla_type);
			}
		}
		printf("], %u, " XLAT_FMT ", NULL, 0) = %s\n", len,
		       XLAT_SEL(TEST_NETLINK_MSG_FLAGS,
				TEST_NETLINK_MSG_FLAGS_STR), sprintrc(rc));
	}

	const struct nfgenmsg nfg = { .version = NFNETLINK_V0 };
	void *const nlh0 = midtail_alloc(NLMSG_HDRLEN, sizeof(nfg));
	char type[128];
	snprintf(type, sizeof(type), XLAT_FMT "<<8|" XLAT_FMT,
		 XLAT_ARGS(NFNL_SUBSYS_NFTABLES), XLAT_ARGS(NFT_MSG_NEWTABLE));
	TEST_NETLINK_OBJECT_EX_(
		fd, nlh0, NFT_TYPE, type,
		NLM_F_REQUEST, XLAT_STR(NLM_F_REQUEST), nfg, print_quoted_hex,
		printf("{nfgen_family=" XLAT_FMT ", version=" XLAT_FMT
		       ", res_id=htons(0)}",
		       XLAT_ARGS(AF_UNSPEC), XLAT_ARGS(NFNETLINK_V0)));
}

int main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	int fd = create_nl_socket(NETLINK_NETFILTER);

	test_nlmsg_type(fd);
	test_nlmsg_done(fd);
	test_nfgenmsg(fd);

	printf("+++ exited with 0 +++\n");

	return 0;
}
