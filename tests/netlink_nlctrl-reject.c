/*
 * Check that rejected controller messages cannot change family mappings.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "test_netlink.h"
#include "test_nlctrl.h"
#include "msghdr.h"

static void
check_recvmsg_flags_id_name(const int fd, const struct dyn_msg_buf *const m,
			    const unsigned int iov_len,
			    const int msg_flags,
			    const char *const msg_flags_str,
			    const int call_flags,
			    const char *const call_flags_str,
			    const uint16_t id, const char *const name)
{
	struct sockaddr_nl from = { .nl_family = AF_NETLINK, .nl_pid = 0 };
	struct iovec iov = { .iov_base = (void *) m, .iov_len = iov_len };

	inject_recvmsg_flags(fd, &from, sizeof(from), &iov, 1,
			     msg_flags, call_flags);

	printf("recvmsg(%d, {msg_name={sa_family=AF_NETLINK, nl_pid=0"
	       ", nl_groups=00000000}, msg_namelen=12"
	       ", msg_iov=[{iov_base=[{nlmsg_len=%u, nlmsg_type=nlctrl"
	       ", nlmsg_flags=0, nlmsg_seq=%u, nlmsg_pid=%d}"
	       ", {cmd=CTRL_CMD_NEWFAMILY, version=%u}"
	       ", [[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, %#x]"
	       ", [{nla_len=%zu, nla_type=CTRL_ATTR_FAMILY_NAME}"
	       ", \"%s\"]]], iov_len=%u}], msg_iovlen=1"
	       ", msg_controllen=0, msg_flags=%s}, %s) = 4096 (INJECTED)\n",
	       fd, m->nlh.nlmsg_len, m->nlh.nlmsg_seq, (int) m->nlh.nlmsg_pid,
	       m->genl.version, id, NLA_HDRLEN + strlen(name) + 1, name,
	       iov_len, msg_flags_str, call_flags_str);
}

static void
assert_test_family(const int fd, void *const nlh0, const char *const name)
{
	if (name)
		assert_family_name(fd, nlh0, 0x3e4, name);
	else
		assert_unknown_family(fd, nlh0, 0x3e4);
}

static void
test_ignored_directions_and_sources(const int fd, void *const nlh0,
				    const unsigned int port_id,
				    const char *const name)
{
	struct dyn_msg_buf m;
	unsigned int len;
	unsigned int seq = 10;

	assert_test_family(fd, nlh0, name);

	/* Outgoing sendto with CTRL_CMD_NEWFAMILY and NLM_F_REQUEST. */
	len = init_nlctrl_msg(&m, NLM_F_REQUEST, seq, 0,
			      CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_send");
	TEST_NETLINK_(fd, nlh0, GENL_ID_CTRL, "nlctrl",
		      NLM_F_REQUEST, "NLM_F_REQUEST",
		      len - NLMSG_HDRLEN, &m.genl, len - NLMSG_HDRLEN,
		      printf("{cmd=CTRL_CMD_NEWFAMILY, version=1}, "
			     "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
			     ", 0x3e4], "
			     "[{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			     ", \"dyn_send\"]]"));
	assert_test_family(fd, nlh0, name);

	/* Outgoing sendmmsg without NLM_F_REQUEST and with nl_pid=0 dst. */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_mmsg");
	struct sockaddr_nl dst = { .nl_family = AF_NETLINK, .nl_pid = 0 };
	struct iovec s_iov = { .iov_base = &m, .iov_len = len };
	struct mmsghdr s_mmh = {
		.msg_hdr = {
			.msg_name = &dst,
			.msg_namelen = sizeof(dst),
			.msg_iov = &s_iov,
			.msg_iovlen = 1,
		},
	};
	int rc = send_mmsg(fd, &s_mmh, 1, MSG_DONTWAIT);
	printf("sendmmsg(%d, [{msg_hdr={msg_name={sa_family=AF_NETLINK"
	       ", nl_pid=0, nl_groups=00000000}, msg_namelen=12"
	       ", msg_iov=[{iov_base=[{nlmsg_len=%u, nlmsg_type=nlctrl"
	       ", nlmsg_flags=0, nlmsg_seq=%u, nlmsg_pid=%d}"
	       ", {cmd=CTRL_CMD_NEWFAMILY, version=1}"
	       ", [[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
	       ", [{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
	       ", \"dyn_mmsg\"]]], iov_len=%u}], msg_iovlen=1"
	       ", msg_controllen=0, msg_flags=0}",
	       fd, len, seq, (int) port_id, len);
	if (rc == 1)
		printf(", msg_len=%u", s_mmh.msg_len);
	printf("}], 1, " XLAT_FMT ") = %s\n",
	       XLAT_ARGS(MSG_DONTWAIT), sprintrc(rc));
	assert_test_family(fd, nlh0, name);

	/* recvmsg from non-kernel sockaddr_nl.nl_pid != 0. */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_user");
	check_recvmsg_one(fd, 12345, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_user\"]]");
	assert_test_family(fd, nlh0, name);

	/* recvmsg with msg_name == NULL. */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_noname");
	check_recvmsg_addr(fd, NULL, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			   "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
			   ", 0x3e4], "
			   "[{nla_len=15, nla_type=CTRL_ATTR_FAMILY_NAME}"
			   ", \"dyn_noname\"]]");
	assert_test_family(fd, nlh0, name);

	/* recvmsg with truncated msg_namelen (< sizeof(sockaddr_nl)). */
	m.nlh.nlmsg_seq = ++seq;
	check_recvmsg_addr(fd, &dst, 4, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			   "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
			   ", 0x3e4], "
			   "[{nla_len=15, nla_type=CTRL_ATTR_FAMILY_NAME}"
			   ", \"dyn_noname\"]]");
	assert_test_family(fd, nlh0, name);

	/* recvfrom with src_addr == NULL. */
	m.nlh.nlmsg_seq = ++seq;
	check_recvfrom_id_name(fd, &m, len, NULL, 0x3e4, "dyn_noname");
	assert_test_family(fd, nlh0, name);

	/*
	 * MSG_ERRQUEUE in syscall input flags (even when msg_flags == 0)
	 * must suppress learning across recvmsg, recvmmsg, and recvfrom.
	 */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_errq");
	check_recvmsg_flags_id_name(fd, &m, len, 0, "0",
				    MSG_DONTWAIT | MSG_ERRQUEUE,
				    "MSG_DONTWAIT|MSG_ERRQUEUE",
				    0x3e4, "dyn_errq");
	assert_test_family(fd, nlh0, name);

	m.nlh.nlmsg_seq = ++seq;
	check_recvmmsg_flags_id_name(fd, &m, len, 0, "0",
				     MSG_DONTWAIT | MSG_ERRQUEUE,
				     "MSG_DONTWAIT|MSG_ERRQUEUE",
				     false, 0x3e4, "dyn_errq");
	assert_test_family(fd, nlh0, name);

	m.nlh.nlmsg_seq = ++seq;
	check_recvfrom_flags_id_name(fd, &m, len, MSG_DONTWAIT | MSG_ERRQUEUE,
				     "MSG_DONTWAIT|MSG_ERRQUEUE",
				     &dst, 0x3e4, "dyn_errq");
	assert_test_family(fd, nlh0, name);

	/* Nested NLMSG_ERROR echo from nl_pid=0. */
	struct {
		struct nlmsghdr nlh;
		int error;
		struct dyn_msg_buf inner;
	} err_msg;
	memset(&err_msg, 0, sizeof(err_msg));
	len = init_nlctrl_msg(&err_msg.inner, 0, ++seq, port_id,
			      CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&err_msg.inner, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&err_msg.inner, &len, CTRL_ATTR_FAMILY_NAME,
			 "dyn_err");
	unsigned int total_err_len =
		NLMSG_HDRLEN + sizeof(err_msg.error) + len;
	err_msg.nlh.nlmsg_len = total_err_len;
	err_msg.nlh.nlmsg_type = NLMSG_ERROR;
	err_msg.nlh.nlmsg_seq = seq;
	err_msg.nlh.nlmsg_pid = port_id;
	err_msg.error = -2;
	struct iovec err_iov = {
		.iov_base = &err_msg,
		.iov_len = total_err_len,
	};
	inject_recvmsg(fd, &dst, sizeof(dst), &err_iov, 1);
	printf("recvmsg(%d, {msg_name={sa_family=AF_NETLINK, nl_pid=0"
	       ", nl_groups=00000000}, msg_namelen=12"
	       ", msg_iov=[{iov_base=[{nlmsg_len=%u, nlmsg_type=NLMSG_ERROR"
	       ", nlmsg_flags=0, nlmsg_seq=%u, nlmsg_pid=%d}"
	       ", {error=-ENOENT, msg=[{nlmsg_len=%u, nlmsg_type=nlctrl"
	       ", nlmsg_flags=0, nlmsg_seq=%u, nlmsg_pid=%d}"
	       ", {cmd=CTRL_CMD_NEWFAMILY, version=1}"
	       ", [[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
	       ", [{nla_len=12, nla_type=CTRL_ATTR_FAMILY_NAME}"
	       ", \"dyn_err\"]]]}], iov_len=%u}], msg_iovlen=1"
	       ", msg_controllen=0, msg_flags=0}, " XLAT_FMT
	       ") = 4096 (INJECTED)\n",
	       fd, total_err_len, seq, (int) port_id, len, seq, (int) port_id,
	       total_err_len, XLAT_ARGS(MSG_DONTWAIT));
	assert_test_family(fd, nlh0, name);
}

static void
test_truncated_messages_ignored(const int fd, void *const nlh0,
				const unsigned int port_id,
				const char *const name)
{
	struct dyn_msg_buf m;
	unsigned int seq = 100;

	/*
	 * Complete ID + NAME fit in iov[0], while a trailing duplicate ID
	 * sits in iov[1].  strace must not learn when len < nlmsg_len.
	 */
	unsigned int len = init_nlctrl_msg(&m, 0, seq, port_id,
					   CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_split");
	const unsigned int part1_len = len;
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e2);

	char *tail_bytes = (char *) &m + part1_len;
	const unsigned int part2_len = len - part1_len;
	struct sockaddr_nl from0 = { .nl_family = AF_NETLINK, .nl_pid = 0 };
	struct iovec iov[2] = {
		{ .iov_base = &m, .iov_len = part1_len },
		{ .iov_base = tail_bytes, .iov_len = part2_len },
	};
	inject_recvmsg(fd, &from0, sizeof(from0), iov, 2);
	printf("recvmsg(%d, {msg_name={sa_family=AF_NETLINK, nl_pid=0"
	       ", nl_groups=00000000}, msg_namelen=12"
	       ", msg_iov=[{iov_base=[{nlmsg_len=%u, nlmsg_type=nlctrl"
	       ", nlmsg_flags=0, nlmsg_seq=%u, nlmsg_pid=%d}"
	       ", {cmd=CTRL_CMD_NEWFAMILY, version=1}"
	       ", [[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
	       ", [{nla_len=14, nla_type=CTRL_ATTR_FAMILY_NAME}"
	       ", \"dyn_split\"]]], iov_len=%u}, {iov_base=",
	       fd, len, seq, (int) port_id, part1_len);
	print_quoted_hex(tail_bytes, part2_len);
	printf(", iov_len=%u}], msg_iovlen=2, msg_controllen=0"
	       ", msg_flags=0}, " XLAT_FMT ") = 4096 (INJECTED)\n",
	       part2_len, XLAT_ARGS(MSG_DONTWAIT));
	assert_test_family(fd, nlh0, name);

	/* Truncated recvfrom buffer (len < nlmsghdr.nlmsg_len). */
	m.nlh.nlmsg_seq = ++seq;
	check_recvfrom_id_name(fd, &m, part1_len, &from0, 0x3e4, "dyn_split");
	assert_test_family(fd, nlh0, name);

	/*
	 * Complete leading NEWFAMILY in a known-truncated receive
	 * (MSG_TRUNC in msg_flags for recvmsg/recvmmsg, or MSG_TRUNC with
	 * rval > buf_len for recvfrom): readable prefix is still decoded,
	 * but learning is conservatively suppressed.
	 */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_trunc");
	check_recvmsg_flags_id_name(fd, &m, len, MSG_TRUNC, "MSG_TRUNC",
				    MSG_DONTWAIT, "MSG_DONTWAIT",
				    0x3e4, "dyn_trunc");
	assert_test_family(fd, nlh0, name);

	m.nlh.nlmsg_seq = ++seq;
	check_recvmmsg_flags_id_name(fd, &m, len, MSG_TRUNC, "MSG_TRUNC",
				     MSG_DONTWAIT, "MSG_DONTWAIT",
				     false, 0x3e4, "dyn_trunc");
	assert_test_family(fd, nlh0, name);

	m.nlh.nlmsg_seq = ++seq;
	check_recvfrom_flags_id_name(fd, &m, len, MSG_TRUNC | MSG_DONTWAIT,
				     "MSG_TRUNC|MSG_DONTWAIT",
				     &from0, 0x3e4, "dyn_trunc");
	assert_test_family(fd, nlh0, name);
}

static void
test_malformed_nlctrl_ignored(const int fd, void *const nlh0,
			      const unsigned int port_id,
			      const char *const name)
{
	struct dyn_msg_buf m;
	unsigned int len;
	unsigned int seq = 200;

	/* Table-driven invalid (ID, NAME) pairs */
	static const struct {
		uint16_t flags;
		const char *flags_str;
		uint8_t cmd;
		const char *cmd_str;
		uint16_t id_flags;
		const char *id_type_str;
		uint16_t id;
		uint16_t name_flags;
		const char *name_type_str;
		const char *name;
		unsigned int name_len;
		const char *name_exp;
	} bad_pairs[] = {
		{ .cmd = CTRL_CMD_DELFAMILY, .cmd_str = "CTRL_CMD_DELFAMILY",
		  .id = 0x3e4, .name = "dyn_del" },
		{ .flags = NLM_F_REQUEST, .flags_str = "NLM_F_REQUEST",
		  .id = 0x3e4, .name = "dyn_del" },
		{ .id = 0, .name = "dyn_zero" },
		{ .id = GENL_MAX_ID + 1, .name = "dyn_hi1" },
		{ .id = 0x1234, .name = "dyn_hi2" },
		{ .id = 0x3e4, .name = "" },
		{ .id = 0x3e4, .name = "AAAAAAAA", .name_len = 8,
		  .name_exp = "\"AAAAAAAA\"..." },
		{ .id = 0x3e4, .name = "foo\0A", .name_len = 5,
		  .name_exp = "\"foo\\0A\"..." },
		{ .id = 0x3e4, .name = "abcdefghijklmnop" },
		{ .id = 0x3e4, .id_flags = NLA_F_NESTED,
		  .id_type_str = "NLA_F_NESTED|CTRL_ATTR_FAMILY_ID",
		  .name = "dyn_flag1" },
		{ .id = 0x3e4, .name_flags = NLA_F_NET_BYTEORDER,
		  .name_type_str = "NLA_F_NET_BYTEORDER|CTRL_ATTR_FAMILY_NAME",
		  .name = "dyn_flag2" },
		/* Unsafe names: control chars, delimiters, edge space/dot/- */
		{ .id = 0x3e4, .name = "dyn\nbad",
		  .name_exp = "\"dyn\\nbad\"" },
		{ .id = 0x3e4, .name = "dyn\tbad",
		  .name_exp = "\"dyn\\tbad\"" },
		{ .id = 0x3e4, .name = "dyn*/bad" },
		{ .id = 0x3e4, .name = "dyn,bad" },
		{ .id = 0x3e4, .name = " dyn" },
		{ .id = 0x3e4, .name = "dyn " },
		{ .id = 0x3e4, .name = ".dyn" },
		{ .id = 0x3e4, .name = "dyn." },
		{ .id = 0x3e4, .name = "-dyn" },
	};

	for (size_t i = 0; i < ARRAY_SIZE(bad_pairs); ++i) {
		const uint8_t cmd =
			bad_pairs[i].cmd ? bad_pairs[i].cmd
					 : CTRL_CMD_NEWFAMILY;
		const char *const cmd_str =
			bad_pairs[i].cmd_str ? bad_pairs[i].cmd_str
					     : "CTRL_CMD_NEWFAMILY";
		const char *const flags_str =
			bad_pairs[i].flags_str ? bad_pairs[i].flags_str : "0";
		const char *const id_type_str =
			bad_pairs[i].id_type_str ? bad_pairs[i].id_type_str
						 : "CTRL_ATTR_FAMILY_ID";
		const char *const name_type_str =
			bad_pairs[i].name_type_str ? bad_pairs[i].name_type_str
						   : "CTRL_ATTR_FAMILY_NAME";
		const unsigned int name_len =
			bad_pairs[i].name_len ? bad_pairs[i].name_len
					      : strlen(bad_pairs[i].name) + 1;

		len = init_nlctrl_msg(&m, bad_pairs[i].flags, ++seq, port_id,
				      cmd, 1);
		append_id_attr(&m, &len,
			       CTRL_ATTR_FAMILY_ID | bad_pairs[i].id_flags,
			       bad_pairs[i].id);
		append_attr(&m, &len,
			    CTRL_ATTR_FAMILY_NAME | bad_pairs[i].name_flags,
			    bad_pairs[i].name, name_len);
		if (bad_pairs[i].name_exp)
			check_recvmsg_one(fd, 0, &m, len, flags_str, cmd_str,
					  "[[{nla_len=6, nla_type=%s}, %#x], "
					  "[{nla_len=%u, nla_type=%s}, %s]]",
					  id_type_str, bad_pairs[i].id,
					  NLA_HDRLEN + name_len,
					  name_type_str,
					  bad_pairs[i].name_exp);
		else
			check_recvmsg_one(fd, 0, &m, len, flags_str, cmd_str,
					  "[[{nla_len=6, nla_type=%s}, %#x], "
					  "[{nla_len=%u, nla_type=%s}"
					  ", \"%s\"]]",
					  id_type_str, bad_pairs[i].id,
					  NLA_HDRLEN + name_len,
					  name_type_str, bad_pairs[i].name);
	}

	/* Missing name / missing ID */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
			  ", 0x3e4]");

	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_noid");
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_noid\"]");

	/* Oversized ID attr (8 bytes total) */
	uint32_t wide_id = 0x3e4;
	uint16_t wide_head;
	memcpy(&wide_head, &wide_id, sizeof(wide_head));
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_attr(&m, &len, CTRL_ATTR_FAMILY_ID, &wide_id, sizeof(wide_id));
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_wide");
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=8, nla_type=CTRL_ATTR_FAMILY_ID}, %#x], "
			  "[{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_wide\"]]", wide_head);

	/* Truncated ID attr (5 bytes total) */
	uint8_t short_id = 0x34;
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_attr(&m, &len, CTRL_ATTR_FAMILY_ID, &short_id, sizeof(short_id));
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_short");
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=5, nla_type=CTRL_ATTR_FAMILY_ID}"
			  ", \"\\x34\"], "
			  "[{nla_len=14, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_short\"]]");

	/* Duplicate ID / duplicate zero-payload ID */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e2);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_dupid");
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
			  ", 0x3e2], "
			  "[{nla_len=14, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_dupid\"]]");
	assert_test_family(fd, nlh0, name);
	assert_unknown_family(fd, nlh0, 0x3e2);

	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_attr(&m, &len, CTRL_ATTR_FAMILY_ID, NULL, 0);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_empid");
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", {nla_len=4, nla_type=CTRL_ATTR_FAMILY_ID}, "
			  "[{nla_len=14, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_empid\"]]");

	/* Duplicate name / duplicate zero-payload name */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_dup1");
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_dup2");
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_dup1\"], "
			  "[{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_dup2\"]]");

	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_empnm");
	append_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, NULL, 0);
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=14, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_empnm\"], "
			  "{nla_len=4, nla_type=CTRL_ATTR_FAMILY_NAME}]");

	/* Declared nla_len exceeds remaining stream */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	struct nlattr *bad_nla =
		append_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_oob", 8);
	bad_nla->nla_len = 100;
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=100, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_oob\"]]");

	/* Trailing junk bytes (< NLA_HDRLEN) after valid ID + name */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_trail");
	m.attrs[len - (NLMSG_HDRLEN + GENL_HDRLEN)] = 'x';
	m.attrs[len - (NLMSG_HDRLEN + GENL_HDRLEN) + 1] = 'y';
	len += 2;
	m.nlh.nlmsg_len = len;
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=14, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_trail\"], \"\\x78\\x79\"]");

	/* Unreadable ID payload (page-boundary fault after valid NAME) */
	const unsigned int fault_name_len = NLA_ALIGN(NLA_HDRLEN + 10);
	const unsigned int fault_hdr_len =
		NLMSG_HDRLEN + GENL_HDRLEN + fault_name_len + NLA_HDRLEN;
	const unsigned int fault_total_len =
		fault_hdr_len + NLA_ALIGN(sizeof(uint16_t));
	struct dyn_msg_buf *const fm = tail_alloc(fault_hdr_len);
	struct nlattr *fnla = (struct nlattr *) fm->attrs;
	fm->nlh.nlmsg_len = fault_total_len;
	fm->nlh.nlmsg_type = GENL_ID_CTRL;
	fm->nlh.nlmsg_flags = 0;
	fm->nlh.nlmsg_seq = ++seq;
	fm->nlh.nlmsg_pid = port_id;
	fm->genl.cmd = CTRL_CMD_NEWFAMILY;
	fm->genl.version = 1;
	fm->genl.reserved = 0;
	fnla->nla_len = NLA_HDRLEN + 10;
	fnla->nla_type = CTRL_ATTR_FAMILY_NAME;
	memcpy(fnla + 1, "dyn_fault", 10);
	struct nlattr *fnla2 = (struct nlattr *) (fm->attrs + fault_name_len);
	fnla2->nla_len = NLA_HDRLEN + sizeof(uint16_t);
	fnla2->nla_type = CTRL_ATTR_FAMILY_ID;
	check_recvmsg_one(fd, 0, fm, fault_total_len, "0",
			  "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=14, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_fault\"], "
			  "[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, %p]]",
			  fnla2 + 1);

	/* None of the above invalid/out-of-range messages may poison cache */
	assert_test_family(fd, nlh0, name);
	assert_unknown_family(fd, nlh0, GENL_MAX_ID + 1);
	assert_unknown_family(fd, nlh0, 0x1234);
}

static void
assert_nlctrl_decoded(const int fd, void *const nlh0)
{
	const struct genlmsghdr hdr = {
		.cmd = CTRL_CMD_GETFAMILY,
		.version = 1,
	};

	TEST_NETLINK_(fd, nlh0, GENL_ID_CTRL, "nlctrl", 0, "0",
		      sizeof(hdr), &hdr, sizeof(hdr),
		      printf("{cmd=CTRL_CMD_GETFAMILY, version=1}"));
}

static void
test_fixed_mapping(const int fd, void *const nlh0, const unsigned int port_id)
{
	unsigned int seq = 300;

	/* Static GENL_ID_CTRL <-> "nlctrl" protection in both directions. */
	assert_nlctrl_decoded(fd, nlh0);

	check_newfamily(fd, port_id, &seq, 2, GENL_ID_CTRL, "evil_ctrl");
	assert_nlctrl_decoded(fd, nlh0);

	assert_unknown_family(fd, nlh0, 0x3e9);
	check_newfamily(fd, port_id, &seq, 2, 0x3e9, "nlctrl");
	assert_unknown_family(fd, nlh0, 0x3e9);
	assert_nlctrl_decoded(fd, nlh0);

	/* Subsequent valid NEWFAMILY on GENL_ID_CTRL still learns */
	assert_unknown_family(fd, nlh0, 0x3ed);
	check_newfamily(fd, port_id, &seq, 2, 0x3ed, "dyn_after");
	assert_family_name(fd, nlh0, 0x3ed, "dyn_after");
}

static void
test_malformed_update(const int fd, void *const nlh0,
		      const unsigned int port_id)
{
	unsigned int seq = 400;

	/* Malformed duplicate after learning must not overwrite dyn_fam1. */
	struct dyn_msg_buf m;
	unsigned int len = init_nlctrl_msg(&m, 0, ++seq, port_id,
					   CTRL_CMD_NEWFAMILY, 2);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_bad");
	append_attr(&m, &len, CTRL_ATTR_FAMILY_ID, NULL, 0);
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=12, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_bad\"], "
			  "{nla_len=4, nla_type=CTRL_ATTR_FAMILY_ID}]");
	assert_family_name(fd, nlh0, 0x3e4, "dyn_fam1");
}

static void
test_rejected_messages(const int fd, void *const nlh0,
		       const unsigned int port_id, const char *const name)
{
	test_ignored_directions_and_sources(fd, nlh0, port_id, name);
	test_truncated_messages_ignored(fd, nlh0, port_id, name);
	test_malformed_nlctrl_ignored(fd, nlh0, port_id, name);
}

int
main(void)
{
	static const uint16_t ids[] = {
		0x3e2, 0x3e4, 0x3e9, 0x3ed, GENL_MAX_ID + 1, 0x1234
	};
	unsigned int port_id;
	const int fd = setup_nlctrl_socket(&port_id);
	require_unused_family_ids(fd, ids, ARRAY_SIZE(ids));

	void *const nlh0 = midtail_alloc(NLMSG_SPACE(sizeof(struct genlmsghdr)),
					 256);
	/* Neither an unused ID nor an existing mapping may be changed. */
	test_rejected_messages(fd, nlh0, port_id, NULL);
	unsigned int seq = 0;
	check_newfamily(fd, port_id, &seq, 2, 0x3e4, "dyn_fam1");
	test_rejected_messages(fd, nlh0, port_id, "dyn_fam1");
	test_malformed_update(fd, nlh0, port_id);
	test_fixed_mapping(fd, nlh0, port_id);

	puts("+++ exited with 0 +++");
	return 0;
}
