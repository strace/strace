/*
 * Check dynamic Generic Netlink family ID learning from CTRL_CMD_NEWFAMILY.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "test_nlctrl.h"

#include <stdio.h>
#include <string.h>

static void
test_learn_before_initial_dump(const int fd, void *const nlh0,
			       const unsigned int port_id)
{
	unsigned int seq = 0;

	/*
	 * Learn from a valid kernel NEWFAMILY before any dynamic family ID
	 * lookup triggers the initial registry dump, then verify the learned
	 * mapping survives the initial dump.
	 */
	check_newfamily(fd, port_id, &seq, 2, 0x3e0, "dyn_early");
	assert_family_name(fd, nlh0, 0x3e0, "dyn_early");
}

static void
test_positive_learning(const int fd, void *const nlh0,
		       const unsigned int port_id)
{
	struct dyn_msg_buf m;
	unsigned int len;
	unsigned int seq = 300;
	struct sockaddr_nl from0 = { .nl_family = AF_NETLINK, .nl_pid = 0 };

	/* 1. Positive (ID then NAME) via recvmsg from nl_pid=0 */
	len = init_nlctrl_msg(&m, 0, seq, port_id, CTRL_CMD_NEWFAMILY, 2);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_fam1");
	uint32_t ver = 2;
	append_attr(&m, &len, CTRL_ATTR_VERSION, &ver, sizeof(ver));
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_fam1\"], "
			  "[{nla_len=8, nla_type=CTRL_ATTR_VERSION}, 2]]");
	assert_family_name(fd, nlh0, 0x3e4, "dyn_fam1");

	/* 2. Reverse order (NAME then ID) with nested CTRL_ATTR_OPS */
	assert_unknown_family(fd, nlh0, 0x3e5);
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 2);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_fam2");
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e5);
	struct {
		struct nlattr item;
		struct {
			struct nlattr h;
			uint32_t v;
		} id;
	} ops_payload = {
		.item = {
			.nla_len = sizeof(ops_payload),
			.nla_type = 1,
		},
		.id = {
			.h = {
				.nla_len = sizeof(ops_payload.id),
				.nla_type = CTRL_ATTR_OP_ID,
			},
			.v = CTRL_CMD_NEWMCAST_GRP,
		},
	};
	append_attr(&m, &len, CTRL_ATTR_OPS, &ops_payload, sizeof(ops_payload));
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_fam2\"], "
			  "[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e5]"
			  ", [{nla_len=%zu, nla_type=CTRL_ATTR_OPS}, "
			  "[{nla_len=%zu, nla_type=0x1}, "
			  "[{nla_len=8, nla_type=CTRL_ATTR_OP_ID}, %u]]]]",
			  NLA_HDRLEN + sizeof(ops_payload),
			  sizeof(ops_payload), CTRL_CMD_NEWMCAST_GRP);
	assert_family_name(fd, nlh0, 0x3e5, "dyn_fam2");

	/* 3. Learning via recvfrom (src_addr.nl_pid == 0) */
	assert_unknown_family(fd, nlh0, 0x3e6);
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 2);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e6);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_fam3");
	check_recvfrom_id_name(fd, &m, len, &from0, 0x3e6, "dyn_fam3");
	assert_family_name(fd, nlh0, 0x3e6, "dyn_fam3");

	/* 4. Learning via recvmmsg (msg_name.nl_pid == 0) */
	assert_unknown_family(fd, nlh0, 0x3e7);
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 2);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_fam4");
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e7);
	check_recvmmsg_flags_id_name(fd, &m, len, 0, "0",
				     MSG_DONTWAIT, "MSG_DONTWAIT",
				     true, 0x3e7, "dyn_fam4");
	assert_family_name(fd, nlh0, 0x3e7, "dyn_fam4");

	/* 5a. A family moves to a different ID. */
	check_newfamily(fd, port_id, &seq, 2, 0x3e8, "dyn_fam1");
	assert_unknown_family(fd, nlh0, 0x3e4);
	assert_family_name(fd, nlh0, 0x3e8, "dyn_fam1");

	/* 5b. A different family reuses the same ID. */
	check_newfamily(fd, port_id, &seq, 2, 0x3e8, "dyn_fam5");
	assert_family_name(fd, nlh0, 0x3e8, "dyn_fam5");

	/* 5c. Both the ID and name displace existing mappings. */
	check_newfamily(fd, port_id, &seq, 2, 0x3e8, "dyn_fam2");
	assert_unknown_family(fd, nlh0, 0x3e5);
	assert_family_name(fd, nlh0, 0x3e8, "dyn_fam2");

	/* 6. Multiple messages in single recvmsg buffer */
	struct dyn_msg_buf t1, t2;
	unsigned int len1 = init_nlctrl_msg(&t1, NLM_F_MULTI, ++seq, port_id,
					    CTRL_CMD_NEWFAMILY, 2);
	append_id_attr(&t1, &len1, CTRL_ATTR_FAMILY_ID, 0x3ea);
	append_name_attr(&t1, &len1, CTRL_ATTR_FAMILY_NAME, "dyn_m1");
	unsigned int len2 = init_nlctrl_msg(&t2, NLM_F_MULTI, seq, port_id,
					    CTRL_CMD_NEWFAMILY, 2);
	append_name_attr(&t2, &len2, CTRL_ATTR_FAMILY_NAME, "dyn_m2");
	append_id_attr(&t2, &len2, CTRL_ATTR_FAMILY_ID, 0x3eb);
	char mbuf[256];
	memcpy(mbuf, &t1, len1);
	memcpy(mbuf + len1, &t2, len2);
	const unsigned int mlen = len1 + len2;
	struct iovec miov = { .iov_base = mbuf, .iov_len = mlen };
	inject_recvmsg(fd, &from0, sizeof(from0), &miov, 1);
	printf("recvmsg(%d, {msg_name={sa_family=AF_NETLINK, nl_pid=0"
	       ", nl_groups=00000000}, msg_namelen=12, msg_iov=[{iov_base=["
	       "[{nlmsg_len=%u, nlmsg_type=nlctrl, nlmsg_flags=NLM_F_MULTI"
	       ", nlmsg_seq=%u, nlmsg_pid=%d}, {cmd=CTRL_CMD_NEWFAMILY"
	       ", version=2}, [[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
	       ", 0x3ea], [{nla_len=11, nla_type=CTRL_ATTR_FAMILY_NAME}"
	       ", \"dyn_m1\"]]], "
	       "[{nlmsg_len=%u, nlmsg_type=nlctrl, nlmsg_flags=NLM_F_MULTI"
	       ", nlmsg_seq=%u, nlmsg_pid=%d}, {cmd=CTRL_CMD_NEWFAMILY"
	       ", version=2}, [[{nla_len=11, nla_type=CTRL_ATTR_FAMILY_NAME}"
	       ", \"dyn_m2\"], [{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
	       ", 0x3eb]]]], iov_len=%u}], msg_iovlen=1, msg_controllen=0"
	       ", msg_flags=0}, " XLAT_FMT ") = 4096 (INJECTED)\n",
	       fd, len1, seq, (int) port_id, len2, seq, (int) port_id,
	       mlen, XLAT_ARGS(MSG_DONTWAIT));
	assert_family_name(fd, nlh0, 0x3ea, "dyn_m1");
	assert_family_name(fd, nlh0, 0x3eb, "dyn_m2");

	/* 7. Multi-iovec continuation followed by complete NEWFAMILY */
	assert_unknown_family(fd, nlh0, 0x3ec);
	struct {
		struct nlmsghdr nlh;
		char payload[8];
	} noop = {
		.nlh = {
			.nlmsg_len = NLMSG_HDRLEN + 8,
			.nlmsg_type = NLMSG_NOOP,
			.nlmsg_seq = ++seq,
			.nlmsg_pid = port_id,
		},
		.payload = { 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h' },
	};
	struct dyn_msg_buf t3;
	unsigned int len3 = init_nlctrl_msg(&t3, 0, seq, port_id,
					    CTRL_CMD_NEWFAMILY, 2);
	append_id_attr(&t3, &len3, CTRL_ATTR_FAMILY_ID, 0x3ec);
	append_name_attr(&t3, &len3, CTRL_ATTR_FAMILY_NAME, "dyn_cont");
	char iov1_buf[4 + sizeof(t3)];
	memcpy(iov1_buf, &noop.payload[4], 4);
	memcpy(iov1_buf + 4, &t3, len3);
	struct iovec ciov[2] = {
		{ .iov_base = &noop, .iov_len = NLMSG_HDRLEN + 4 },
		{ .iov_base = iov1_buf, .iov_len = 4 + len3 },
	};
	inject_recvmsg(fd, &from0, sizeof(from0), ciov, 2);
	printf("recvmsg(%d, {msg_name={sa_family=AF_NETLINK, nl_pid=0"
	       ", nl_groups=00000000}, msg_namelen=12, msg_iov=["
	       "{iov_base=[{nlmsg_len=24, nlmsg_type=NLMSG_NOOP"
	       ", nlmsg_flags=0, nlmsg_seq=%u, nlmsg_pid=%d}, ",
	       fd, seq, (int) port_id);
	print_quoted_hex(noop.payload, 4);
	printf("], iov_len=20}, {iov_base=[");
	print_quoted_hex(&noop.payload[4], 4);
	printf(", [{nlmsg_len=%u, nlmsg_type=nlctrl, nlmsg_flags=0"
	       ", nlmsg_seq=%u, nlmsg_pid=%d}, {cmd=CTRL_CMD_NEWFAMILY"
	       ", version=2}, [[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
	       ", 0x3ec], [{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
	       ", \"dyn_cont\"]]]], iov_len=%u}], msg_iovlen=2"
	       ", msg_controllen=0, msg_flags=0}, " XLAT_FMT
	       ") = 4096 (INJECTED)\n",
	       len3, seq, (int) port_id, 4 + len3, XLAT_ARGS(MSG_DONTWAIT));
	assert_family_name(fd, nlh0, 0x3ec, "dyn_cont");

	/* 8. Valid family names (hyphen, space/dots) up to GENL_MAX_ID */
	assert_unknown_family(fd, nlh0, 0x3ee);
	check_newfamily(fd, port_id, &seq, 2, 0x3ee, "dyn-hyp_1");
	assert_family_name(fd, nlh0, 0x3ee, "dyn-hyp_1");

	assert_unknown_family(fd, nlh0, GENL_MAX_ID);
	check_newfamily(fd, port_id, &seq, 2, GENL_MAX_ID, "802.15.4 MAC");
	assert_family_name(fd, nlh0, GENL_MAX_ID, "802.15.4 MAC");
}

int
main(void)
{
	static const uint16_t ids[] = {
		0x3e0, 0x3e4, 0x3e5, 0x3e6, 0x3e7, 0x3e8,
		0x3ea, 0x3eb, 0x3ec, 0x3ee, GENL_MAX_ID
	};
	unsigned int port_id;
	const int fd = setup_nlctrl_socket(&port_id);
	require_unused_family_ids(fd, ids, ARRAY_SIZE(ids));

	void *const nlh0 = midtail_alloc(NLMSG_SPACE(sizeof(struct genlmsghdr)),
					 256);
	test_learn_before_initial_dump(fd, nlh0, port_id);
	test_positive_learning(fd, nlh0, port_id);

	puts("+++ exited with 0 +++");
	return 0;
}
