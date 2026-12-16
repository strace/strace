/*
 * Copyright (c) 2017, 2018 Chen Jingpiao <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2021 The strace developers.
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
#include <linux/netfilter/nf_tables.h>

static void
print_nf_type(const unsigned int type)
{
	if (type == NFNL_MSG_BATCH_BEGIN) {
		printf(XLAT_FMT, XLAT_ARGS(NFNL_MSG_BATCH_BEGIN));
	} else if (type == (NFNL_SUBSYS_CTNETLINK << 8 | 0xff)) {
		printf(XLAT_FMT "<<8|" XLAT_UNKNOWN_FMT("0xff",
						       "IPCTNL_MSG_CT_???"),
		       XLAT_ARGS(NFNL_SUBSYS_CTNETLINK));
	} else {
		fputs(XLAT_UNKNOWN_FMT("0xff", "NFNL_SUBSYS_???") "<<8|0xff",
		      stdout);
	}
}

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
print_nfgenmsg(const uint16_t res_id, const char *const res_id_name)
{
	printf("{nfgen_family=" XLAT_FMT ", version=" XLAT_FMT ", res_id=",
	       XLAT_ARGS(AF_UNIX), XLAT_ARGS(NFNETLINK_V0));
	if (res_id_name)
		printf(XLAT_FMT, XLAT_SEL(res_id, res_id_name));
	else
		printf("htons(%u)", ntohs(res_id));
	printf("}");
}

static void
test_nfgenmsg(const int fd)
{
	static const struct nlattr nla = {
		.nla_len = sizeof(nla),
		.nla_type = 0x0bcd
	};

	struct nfgenmsg msg = {
		.nfgen_family = AF_UNIX,
		.version = NFNETLINK_V0,
		.res_id = NFNL_SUBSYS_NFTABLES
	};
	char str_buf[NLMSG_ALIGN(sizeof(msg)) + 4];
	char nla_buf[NLMSG_ALIGN(sizeof(msg)) + sizeof(nla)];

	void *const nlh0 = midtail_alloc(NLMSG_HDRLEN,
					 MAX(sizeof(str_buf), sizeof(nla_buf)));
	char nft_type[128];
	snprintf(nft_type, sizeof(nft_type), XLAT_FMT "<<8|" XLAT_FMT,
		 XLAT_ARGS(NFNL_SUBSYS_NFTABLES), XLAT_ARGS(NFT_MSG_NEWTABLE));
	char unknown_type[128];
	snprintf(unknown_type, sizeof(unknown_type),
		 XLAT_FMT "<<8|" XLAT_UNKNOWN_FMT("0xff", "NFT_MSG_???"),
		 XLAT_ARGS(NFNL_SUBSYS_NFTABLES));
	char batch_type[64];
	snprintf(batch_type, sizeof(batch_type), XLAT_FMT,
		 XLAT_ARGS(NFNL_MSG_BATCH_BEGIN));
	const char *const flags = XLAT_STR(NLM_F_REQUEST);
	const char *const nft_res_id = "htons(NFNL_SUBSYS_NFTABLES)";

	TEST_NETLINK_OBJECT_EX_(fd, nlh0,
				NFNL_SUBSYS_NFTABLES << 8 | NFT_MSG_NEWTABLE,
				nft_type, NLM_F_REQUEST, flags,
				msg, print_quoted_hex,
				print_nfgenmsg(msg.res_id,
					       msg.res_id == htons(msg.res_id)
					       ? nft_res_id
					       : "NFNL_SUBSYS_NFTABLES"));

	msg.res_id = htons(NFNL_SUBSYS_NFTABLES);
	TEST_NETLINK_(fd, nlh0,
		      NFNL_SUBSYS_NFTABLES << 8 | NFT_MSG_NEWTABLE,
		      nft_type, NLM_F_REQUEST, flags,
		      sizeof(msg), &msg, sizeof(msg),
		      print_nfgenmsg(msg.res_id, nft_res_id));

	msg.res_id = htons(0xabcd);
	TEST_NETLINK_(fd, nlh0,
		      NFNL_SUBSYS_NFTABLES << 8 | NFT_MSG_NEWTABLE,
		      nft_type, NLM_F_REQUEST, flags,
		      sizeof(msg), &msg, sizeof(msg),
		      print_nfgenmsg(msg.res_id, NULL));

	msg.res_id = htons(NFNL_SUBSYS_NFTABLES);
	TEST_NETLINK_(fd, nlh0, NFNL_MSG_BATCH_BEGIN, batch_type,
		      NLM_F_REQUEST, flags,
		      sizeof(msg), &msg, sizeof(msg),
		      print_nfgenmsg(msg.res_id, NULL));

	msg.res_id = htons(0xabcd);
	memcpy(str_buf, &msg, sizeof(msg));
	memcpy(str_buf + NLMSG_ALIGN(sizeof(msg)), "1234", 4);

	TEST_NETLINK_(fd, nlh0, NFNL_MSG_BATCH_BEGIN, batch_type,
		      NLM_F_REQUEST, flags,
		      sizeof(str_buf), str_buf, sizeof(str_buf),
		      print_nfgenmsg(msg.res_id, NULL);
		      printf(", \"\\x31\\x32\\x33\\x34\""));

	msg.res_id = htons(NFNL_SUBSYS_NFTABLES);
	memcpy(nla_buf, &msg, sizeof(msg));
	memcpy(nla_buf + NLMSG_ALIGN(sizeof(msg)), &nla, sizeof(nla));

	TEST_NETLINK_(fd, nlh0,
		      NFNL_SUBSYS_NFTABLES << 8 | 0xff,
		      unknown_type, NLM_F_REQUEST, flags,
		      sizeof(nla_buf), nla_buf, sizeof(nla_buf),
		      print_nfgenmsg(msg.res_id, nft_res_id);
		      printf(", {nla_len=%d, nla_type=%#x}",
			     nla.nla_len, nla.nla_type));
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
