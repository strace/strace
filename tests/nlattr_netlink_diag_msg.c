/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "kallsyms.h"
#define TEST_NLATTR_MSG_FLAGS (MSG_OOB | MSG_DONTWAIT)
#define TEST_NLATTR_MSG_FLAGS_STR "MSG_OOB|MSG_DONTWAIT"
#include "test_nlattr.h"
#include <linux/netlink_diag.h>
#include <linux/sock_diag.h>

static void
init_netlink_diag_msg(struct nlmsghdr *const nlh, const unsigned int msg_len)
{
	SET_STRUCT(struct nlmsghdr, nlh,
		.nlmsg_len = msg_len,
		.nlmsg_type = SOCK_DIAG_BY_FAMILY,
		.nlmsg_flags = NLM_F_DUMP
	);

	struct netlink_diag_msg *const msg = NLMSG_DATA(nlh);
	SET_STRUCT(struct netlink_diag_msg, msg,
		.ndiag_family = AF_NETLINK,
		.ndiag_type = SOCK_RAW,
		.ndiag_protocol = NETLINK_ROUTE,
		.ndiag_state = NETLINK_CONNECTED
	);
}

static void
print_netlink_diag_msg(const unsigned int msg_len)
{
	printf("{nlmsg_len=%u, nlmsg_type=SOCK_DIAG_BY_FAMILY"
	       ", nlmsg_flags=NLM_F_DUMP, nlmsg_seq=0, nlmsg_pid=0}"
	       ", {ndiag_family=AF_NETLINK, ndiag_type=SOCK_RAW"
	       ", ndiag_protocol=NETLINK_ROUTE, ndiag_state=NETLINK_CONNECTED"
	       ", ndiag_portid=0, ndiag_dst_portid=0, ndiag_dst_group=0"
	       ", ndiag_ino=0, ndiag_cookie=[0, 0]}",
	       msg_len);
}

static void
test_groups(int fd, void *nlh0, unsigned int hdrlen)
{
	static const uint64_t groups[] = {
		UINT64_C(0x8000000180000181),
		UINT64_C(0x8000000000000102),
	};
	static const uint64_t empty = 0;

	/* Do not decode a clipped bitmap even if the prefix is word-aligned. */
	TEST_NLATTR_EX_(fd, nlh0, hdrlen,
			init_netlink_diag_msg, print_netlink_diag_msg,
			NETLINK_DIAG_GROUPS, "NETLINK_DIAG_GROUPS",
			sizeof(groups), sizeof(empty), &empty, sizeof(empty),
			print_quoted_hex(&empty, sizeof(empty)));

#if STRACE_SIZEOF_KERNEL_LONG_T == 4
	FILE *fp = fopen("/proc/kallsyms", "r");
	const unsigned int wordsize = read_kallsyms_wordsize(fp);
	if (fp)
		fclose(fp);
	if (!wordsize) {
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_netlink_diag_msg, print_netlink_diag_msg,
			    NETLINK_DIAG_GROUPS,
			    sizeof(groups), groups, sizeof(groups),
			    print_quoted_hex(groups, sizeof(groups)));
		return;
	}
	if (wordsize == sizeof(uint32_t)) {
		/* This would print [1 31 33 64] with 64-bit words. */
		static const uint32_t groups32[] = { 0x80000001, 0x40000001 };
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_netlink_diag_msg, print_netlink_diag_msg,
			    NETLINK_DIAG_GROUPS,
			    sizeof(groups32[0]), groups32, sizeof(groups32[0]),
			    printf("[1 32]"));
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_netlink_diag_msg, print_netlink_diag_msg,
			    NETLINK_DIAG_GROUPS,
			    sizeof(groups32), groups32, sizeof(groups32),
			    printf("[1 32 33 63]"));
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_netlink_diag_msg, print_netlink_diag_msg,
			    NETLINK_DIAG_GROUPS,
			    sizeof(groups32), groups32, sizeof(groups32[0]),
			    printf("[1 32 ... /* %p */]",
				   RTA_DATA(TEST_NLATTR_nla)
				   + sizeof(groups32[0])));
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_netlink_diag_msg, print_netlink_diag_msg,
			    NETLINK_DIAG_GROUPS, sizeof(groups32) - 1,
			    groups32, sizeof(groups32) - 1,
			    print_quoted_hex(groups32, sizeof(groups32) - 1));
		return;
	}
#endif
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS,
		    sizeof(groups), groups, sizeof(groups),
		    printf("[1 8 9 32 33 64 66 73 128]"));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS, sizeof(groups), groups, 1,
		    printf("%p", RTA_DATA(TEST_NLATTR_nla)));
	/* The first half of a 64-bit word is not a complete word. */
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS, sizeof(groups), groups,
		    sizeof(uint32_t), printf("%p", RTA_DATA(TEST_NLATTR_nla)));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS,
		    sizeof(groups), groups, sizeof(groups[0]),
		    printf("[1 8 9 32 33 64 ... /* %p */]",
			   RTA_DATA(TEST_NLATTR_nla) + sizeof(groups[0])));

	/* Abbreviation must stop before trying to read the next word. */
	static const uint64_t dense = UINT64_MAX;
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS, sizeof(groups), &dense, sizeof(dense),
		    printf("[1");
		    for (unsigned int i = 2; i <= DEFAULT_STRLEN; ++i)
			    printf(" %u", i);
		    printf(" ...]"));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS, sizeof(empty), &empty, sizeof(empty),
		    printf("[]"));
	static const uint64_t leading_empty[] = { 0, 1 };
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS, sizeof(leading_empty), leading_empty,
		    sizeof(leading_empty), printf("[65]"));
	static const uint32_t groups32 = UINT32_C(0x80000181);
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS,
		    sizeof(groups32), &groups32, sizeof(groups32),
		    print_quoted_hex(&groups32, sizeof(groups32)));
	/* A whole 64-bit word and a readable half-word. */
	const unsigned int partial_word = sizeof(groups[0]) + sizeof(groups32);
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS, partial_word, groups, partial_word,
		    print_quoted_hex(groups, partial_word));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_netlink_diag_msg, print_netlink_diag_msg,
		    NETLINK_DIAG_GROUPS, sizeof(groups) - 1, groups,
		    sizeof(groups) - 1,
		    print_quoted_hex(groups, sizeof(groups) - 1));
}

int
main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	static const struct netlink_diag_ring ndr = {
		.ndr_block_size = 0xfabfabdc,
		.ndr_block_nr = 0xabcdabda,
		.ndr_frame_size = 0xcbadbafa,
		.ndr_frame_nr = 0xdbcafadb
	};
	static const uint32_t flags =
		NDIAG_FLAG_CB_RUNNING | NDIAG_FLAG_PKTINFO;

	const int fd = create_nl_socket(NETLINK_SOCK_DIAG);
	const unsigned int hdrlen = sizeof(struct netlink_diag_msg);
	const size_t max_payload = MAX(2 * sizeof(uint64_t), sizeof(ndr));
	void *const nlh0 = midtail_alloc(NLMSG_SPACE(hdrlen),
					 NLA_HDRLEN + max_payload);

	static char pattern[4096];
	fill_memory_ex(pattern, sizeof(pattern), 'a', 'z' - 'a' + 1);

	test_groups(fd, nlh0, hdrlen);

	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_netlink_diag_msg, print_netlink_diag_msg,
			   NETLINK_DIAG_RX_RING, pattern, ndr,
			   printf("{");
			   PRINT_FIELD_U(ndr, ndr_block_size);
			   printf(", ");
			   PRINT_FIELD_U(ndr, ndr_block_nr);
			   printf(", ");
			   PRINT_FIELD_U(ndr, ndr_frame_size);
			   printf(", ");
			   PRINT_FIELD_U(ndr, ndr_frame_nr);
			   printf("}"));

	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_netlink_diag_msg, print_netlink_diag_msg,
			   NETLINK_DIAG_FLAGS, pattern, flags,
			   printf("NDIAG_FLAG_CB_RUNNING|NDIAG_FLAG_PKTINFO"));

	puts("+++ exited with 0 +++");
	return 0;
}
