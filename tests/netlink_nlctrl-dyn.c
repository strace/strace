/*
 * Check dynamic Generic Netlink family ID learning from CTRL_CMD_NEWFAMILY.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include "xmalloc.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "msghdr.h"
#include "netlink.h"
#define TEST_GENL_FAMILY_ID_CHECK
#include "test_netlink.h"
#include <linux/genetlink.h>

struct dyn_msg_buf {
	struct nlmsghdr nlh;
	struct genlmsghdr genl;
	char attrs[256];
};

static unsigned int
init_nlctrl_msg(struct dyn_msg_buf *const m, const uint16_t flags,
		const uint32_t seq, const uint32_t pid,
		const uint8_t cmd, const uint8_t version)
{
	memset(m, 0, sizeof(*m));
	m->nlh.nlmsg_type = GENL_ID_CTRL;
	m->nlh.nlmsg_flags = flags;
	m->nlh.nlmsg_seq = seq;
	m->nlh.nlmsg_pid = pid;
	m->genl.cmd = cmd;
	m->genl.version = version;
	return NLMSG_HDRLEN + GENL_HDRLEN;
}

static struct nlattr *
append_attr(struct dyn_msg_buf *const m, unsigned int *const msg_len,
	    const uint16_t type, const void *const data,
	    const unsigned int data_len)
{
	const unsigned int off = *msg_len - (NLMSG_HDRLEN + GENL_HDRLEN);
	struct nlattr *const nla = (struct nlattr *) (m->attrs + off);
	const unsigned int raw_len = NLA_HDRLEN + data_len;

	nla->nla_len = raw_len;
	nla->nla_type = type;
	if (data_len)
		memcpy(nla + 1, data, data_len);

	*msg_len += NLA_ALIGN(raw_len);
	m->nlh.nlmsg_len = *msg_len;
	return nla;
}

static void
append_id_attr(struct dyn_msg_buf *const m, unsigned int *const msg_len,
	       const uint16_t type, const uint16_t id)
{
	append_attr(m, msg_len, type, &id, sizeof(id));
}

static void
append_name_attr(struct dyn_msg_buf *const m, unsigned int *const msg_len,
		 const uint16_t type, const char *const name)
{
	append_attr(m, msg_len, type, name, strlen(name) + 1);
}

static void
inject_recvmsg_flags(const int fd, struct sockaddr_nl *const from,
		     const socklen_t namelen, const struct iovec *const iov,
		     const size_t iovlen, const int msg_flags,
		     const int call_flags)
{
	struct msghdr mh = {
		.msg_name = from,
		.msg_namelen = namelen,
		.msg_iov = (struct iovec *) iov,
		.msg_iovlen = iovlen,
		.msg_flags = msg_flags,
	};

	ssize_t ret = recvmsg(fd, &mh, call_flags);
	if (ret != 4096)
		error_msg_and_fail("recvmsg returned %zd (expected 4096)", ret);
}

static void
inject_recvmsg(const int fd, struct sockaddr_nl *const from,
	       const socklen_t namelen, const struct iovec *const iov,
	       const size_t iovlen)
{
	inject_recvmsg_flags(fd, from, namelen, iov, iovlen, 0, MSG_DONTWAIT);
}

static void
vcheck_recvmsg_nlctrl(const int fd, struct sockaddr_nl *const from,
		      const socklen_t namelen,
		      const struct dyn_msg_buf *const m,
		      const unsigned int iov_len,
		      const char *const flags_str,
		      const char *const cmd_str,
		      const char *const attrs_fmt, va_list ap)
{
	struct iovec iov = { .iov_base = (void *) m, .iov_len = iov_len };

	inject_recvmsg(fd, from, namelen, &iov, 1);

	printf("recvmsg(%d, {msg_name=", fd);
	if (namelen) {
		printf("{sa_family=AF_NETLINK");
		if (namelen >= sizeof(struct sockaddr_nl))
			printf(", nl_pid=%d, nl_groups=00000000",
			       (int) from->nl_pid);
		else
			printf(", sa_data=\"\\0\\0\"");
		printf("}");
	} else {
		printf("NULL");
	}
	printf(", msg_namelen=%u, msg_iov=[{iov_base=[{nlmsg_len=%u"
	       ", nlmsg_type=nlctrl, nlmsg_flags=%s, nlmsg_seq=%u"
	       ", nlmsg_pid=%d}, {cmd=%s, version=%u}, ",
	       namelen, m->nlh.nlmsg_len, flags_str, m->nlh.nlmsg_seq,
	       (int) m->nlh.nlmsg_pid, cmd_str, m->genl.version);
	vprintf(attrs_fmt, ap);
	printf("], iov_len=%u}], msg_iovlen=1, msg_controllen=0"
	       ", msg_flags=0}, " XLAT_FMT ") = 4096 (INJECTED)\n",
	       iov_len, XLAT_ARGS(MSG_DONTWAIT));
}

static void ATTRIBUTE_FORMAT((printf, 8, 9))
check_recvmsg_addr(const int fd, struct sockaddr_nl *const from,
		   const socklen_t namelen, const struct dyn_msg_buf *const m,
		   const unsigned int iov_len, const char *const flags_str,
		   const char *const cmd_str, const char *const attrs_fmt, ...)
{
	va_list ap;

	va_start(ap, attrs_fmt);
	vcheck_recvmsg_nlctrl(fd, from, namelen, m, iov_len,
			      flags_str, cmd_str, attrs_fmt, ap);
	va_end(ap);
}

static void ATTRIBUTE_FORMAT((printf, 7, 8))
check_recvmsg_one(const int fd, const uint32_t nl_pid,
		  const struct dyn_msg_buf *const m,
		  const unsigned int iov_len, const char *const flags_str,
		  const char *const cmd_str, const char *const attrs_fmt, ...)
{
	struct sockaddr_nl from = {
		.nl_family = AF_NETLINK,
		.nl_pid = nl_pid,
	};
	va_list ap;

	va_start(ap, attrs_fmt);
	vcheck_recvmsg_nlctrl(fd, &from, sizeof(from), m, iov_len,
			      flags_str, cmd_str, attrs_fmt, ap);
	va_end(ap);
}

static void
check_newfamily(const int fd, const unsigned int port_id,
		unsigned int *const seq, const uint8_t version,
		const uint16_t id, const char *const name)
{
	struct dyn_msg_buf m;
	unsigned int len = init_nlctrl_msg(&m, 0, ++(*seq), port_id,
					   CTRL_CMD_NEWFAMILY, version);

	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, id);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, name);
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, %#x], "
			  "[{nla_len=%zu, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"%s\"]]",
			  id, NLA_HDRLEN + strlen(name) + 1, name);
}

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
check_recvmmsg_flags_id_name(const int fd, const struct dyn_msg_buf *const m,
			     const unsigned int iov_len,
			     const int msg_flags,
			     const char *const msg_flags_str,
			     const int call_flags,
			     const char *const call_flags_str,
			     const bool name_first,
			     const uint16_t id, const char *const name)
{
	struct sockaddr_nl from = { .nl_family = AF_NETLINK, .nl_pid = 0 };
	struct iovec iov = { .iov_base = (void *) m, .iov_len = iov_len };
	struct mmsghdr mmh = {
		.msg_hdr = {
			.msg_name = &from,
			.msg_namelen = sizeof(from),
			.msg_iov = &iov,
			.msg_iovlen = 1,
			.msg_flags = msg_flags,
		},
		.msg_len = iov_len,
	};

	int ret = recv_mmsg(fd, &mmh, 1, call_flags, NULL);
	if (ret != 1)
		error_msg_and_fail("recvmmsg returned %d", ret);

	printf("recvmmsg(%d, [{msg_hdr={msg_name={sa_family=AF_NETLINK"
	       ", nl_pid=0, nl_groups=00000000}, msg_namelen=12"
	       ", msg_iov=[{iov_base=[{nlmsg_len=%u, nlmsg_type=nlctrl"
	       ", nlmsg_flags=0, nlmsg_seq=%u, nlmsg_pid=%d}"
	       ", {cmd=CTRL_CMD_NEWFAMILY, version=%u}, ",
	       fd, m->nlh.nlmsg_len, m->nlh.nlmsg_seq, (int) m->nlh.nlmsg_pid,
	       m->genl.version);
	if (name_first)
		printf("[[{nla_len=%zu, nla_type=CTRL_ATTR_FAMILY_NAME}"
		       ", \"%s\"], [{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
		       ", %#x]]",
		       NLA_HDRLEN + strlen(name) + 1, name, id);
	else
		printf("[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, %#x]"
		       ", [{nla_len=%zu, nla_type=CTRL_ATTR_FAMILY_NAME}"
		       ", \"%s\"]]",
		       id, NLA_HDRLEN + strlen(name) + 1, name);
	printf("], iov_len=%u}], msg_iovlen=1, msg_controllen=0"
	       ", msg_flags=%s}, msg_len=%u}], 1, %s, NULL) = 1 (INJECTED)\n",
	       iov_len, msg_flags_str, iov_len, call_flags_str);
}

static void
check_recvfrom_flags_id_name(const int fd, const struct dyn_msg_buf *const m,
			     const unsigned int buf_len,
			     const int call_flags,
			     const char *const call_flags_str,
			     struct sockaddr_nl *const from,
			     const uint16_t id, const char *const name)
{
	socklen_t fromlen = from ? sizeof(*from) : 0;
	ssize_t ret = recvfrom(fd, (void *) m, buf_len, call_flags,
			       (struct sockaddr *) from,
			       from ? &fromlen : NULL);
	if (ret != 4096)
		error_msg_and_fail("recvfrom returned %zd", ret);

	printf("recvfrom(%d, [{nlmsg_len=%u, nlmsg_type=nlctrl, nlmsg_flags=0"
	       ", nlmsg_seq=%u, nlmsg_pid=%d}, {cmd=CTRL_CMD_NEWFAMILY"
	       ", version=%u}, [[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
	       ", %#x], [{nla_len=%zu, nla_type=CTRL_ATTR_FAMILY_NAME}"
	       ", \"%s\"]]], %u, %s, %s) = 4096 (INJECTED)\n",
	       fd, m->nlh.nlmsg_len, m->nlh.nlmsg_seq, (int) m->nlh.nlmsg_pid,
	       m->genl.version, id, NLA_HDRLEN + strlen(name) + 1, name,
	       buf_len, call_flags_str,
	       from ? "{sa_family=AF_NETLINK, nl_pid=0, nl_groups=00000000}"
		      ", [12]"
		    : "NULL, NULL");
}

static void
check_recvfrom_id_name(const int fd, const struct dyn_msg_buf *const m,
		       const unsigned int buf_len,
		       struct sockaddr_nl *const from,
		       const uint16_t id, const char *const name)
{
	check_recvfrom_flags_id_name(fd, m, buf_len, MSG_DONTWAIT,
				     "MSG_DONTWAIT", from, id, name);
}

static void
assert_family_name(const int fd, void *const nlh0, const uint16_t id,
		   const char *const exp_type_str)
{
	struct genlmsghdr hdr = { .cmd = 1, .version = 1 };

	TEST_NETLINK_(fd, nlh0, id, exp_type_str, 0, "0",
		      sizeof(hdr), &hdr, sizeof(hdr),
		      printf("{cmd=0x1, version=1}"));
}

static void
assert_unknown_family(const int fd, void *const nlh0, const uint16_t id)
{
	char *type_str = xasprintf("%#x /* GENERIC_FAMILY_??? */", id);

	assert_family_name(fd, nlh0, id, type_str);
	free(type_str);
}

static void
assert_nlctrl_decoded(const int fd, void *const nlh0)
{
	struct genlmsghdr hdr = { .cmd = CTRL_CMD_GETFAMILY, .version = 1 };

	TEST_NETLINK_(fd, nlh0, GENL_ID_CTRL, "nlctrl", 0, "0",
		      sizeof(hdr), &hdr, sizeof(hdr),
		      printf("{cmd=CTRL_CMD_GETFAMILY, version=1}"));
}

static void
test_learn_before_initial_dump(const int fd, void *const nlh0,
			       const unsigned int port_id, const bool ctrl_only)
{
	unsigned int seq = 0;

	/*
	 * Learn from a valid kernel NEWFAMILY before any dynamic family ID
	 * lookup triggers the initial registry dump, then verify the learned
	 * mapping survives the initial dump.
	 */
	check_newfamily(fd, port_id, &seq, 2, 0x3e0, "dyn_early");
	if (!ctrl_only)
		assert_family_name(fd, nlh0, 0x3e0, "dyn_early");
}

static void
test_ignored_directions_and_sources(const int fd, void *const nlh0,
				    const unsigned int port_id)
{
	struct dyn_msg_buf m;
	unsigned int len;
	unsigned int seq = 10;

	/* 1. Unknown initially */
	assert_unknown_family(fd, nlh0, 0x3e4);

	/* 2. Outgoing sendto with CTRL_CMD_NEWFAMILY and NLM_F_REQUEST */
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
	assert_unknown_family(fd, nlh0, 0x3e4);

	/* 3. Outgoing sendmmsg without NLM_F_REQUEST and nl_pid=0 dst */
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
	assert_unknown_family(fd, nlh0, 0x3e4);

	/* 4. recvmsg from non-kernel sockaddr_nl.nl_pid != 0 */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_user");
	check_recvmsg_one(fd, 12345, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=13, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_user\"]]");
	assert_unknown_family(fd, nlh0, 0x3e4);

	/* 5. recvmsg with msg_name == NULL */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_noname");
	check_recvmsg_addr(fd, NULL, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			   "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
			   ", 0x3e4], "
			   "[{nla_len=15, nla_type=CTRL_ATTR_FAMILY_NAME}"
			   ", \"dyn_noname\"]]");
	assert_unknown_family(fd, nlh0, 0x3e4);

	/* 6. recvmsg with truncated msg_namelen (< sizeof(sockaddr_nl)) */
	m.nlh.nlmsg_seq = ++seq;
	check_recvmsg_addr(fd, &dst, 4, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			   "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}"
			   ", 0x3e4], "
			   "[{nla_len=15, nla_type=CTRL_ATTR_FAMILY_NAME}"
			   ", \"dyn_noname\"]]");
	assert_unknown_family(fd, nlh0, 0x3e4);

	/* 7. recvfrom with src_addr == NULL */
	m.nlh.nlmsg_seq = ++seq;
	check_recvfrom_id_name(fd, &m, len, NULL, 0x3e4, "dyn_noname");
	assert_unknown_family(fd, nlh0, 0x3e4);

	/*
	 * 8. MSG_ERRQUEUE in syscall input flags (even when msg_flags == 0)
	 * must suppress learning across recvmsg, recvmmsg, and recvfrom.
	 */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 1);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_errq");
	check_recvmsg_flags_id_name(fd, &m, len, 0, "0",
				    MSG_DONTWAIT | MSG_ERRQUEUE,
				    "MSG_DONTWAIT|MSG_ERRQUEUE",
				    0x3e4, "dyn_errq");
	assert_unknown_family(fd, nlh0, 0x3e4);

	m.nlh.nlmsg_seq = ++seq;
	check_recvmmsg_flags_id_name(fd, &m, len, 0, "0",
				     MSG_DONTWAIT | MSG_ERRQUEUE,
				     "MSG_DONTWAIT|MSG_ERRQUEUE",
				     false, 0x3e4, "dyn_errq");
	assert_unknown_family(fd, nlh0, 0x3e4);

	m.nlh.nlmsg_seq = ++seq;
	check_recvfrom_flags_id_name(fd, &m, len, MSG_DONTWAIT | MSG_ERRQUEUE,
				     "MSG_DONTWAIT|MSG_ERRQUEUE",
				     &dst, 0x3e4, "dyn_errq");
	assert_unknown_family(fd, nlh0, 0x3e4);

	/* 9. Nested NLMSG_ERROR echo from nl_pid=0 */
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
	assert_unknown_family(fd, nlh0, 0x3e4);
}

static void
test_truncated_messages_ignored(const int fd, void *const nlh0,
				const unsigned int port_id)
{
	struct dyn_msg_buf m;
	unsigned int seq = 100;

	/*
	 * 9a. Complete ID + NAME fit in iov[0], while a trailing duplicate ID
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
	assert_unknown_family(fd, nlh0, 0x3e4);

	/* 9b. Truncated recvfrom buffer (len < nlmsghdr.nlmsg_len) */
	m.nlh.nlmsg_seq = ++seq;
	check_recvfrom_id_name(fd, &m, part1_len, &from0, 0x3e4, "dyn_split");
	assert_unknown_family(fd, nlh0, 0x3e4);

	/*
	 * 9c. Complete leading NEWFAMILY in a known-truncated receive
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
	assert_unknown_family(fd, nlh0, 0x3e4);

	m.nlh.nlmsg_seq = ++seq;
	check_recvmmsg_flags_id_name(fd, &m, len, MSG_TRUNC, "MSG_TRUNC",
				     MSG_DONTWAIT, "MSG_DONTWAIT",
				     false, 0x3e4, "dyn_trunc");
	assert_unknown_family(fd, nlh0, 0x3e4);

	m.nlh.nlmsg_seq = ++seq;
	check_recvfrom_flags_id_name(fd, &m, len, MSG_TRUNC | MSG_DONTWAIT,
				     "MSG_TRUNC|MSG_DONTWAIT",
				     &from0, 0x3e4, "dyn_trunc");
	assert_unknown_family(fd, nlh0, 0x3e4);
}

static void
test_malformed_nlctrl_ignored(const int fd, void *const nlh0,
			      const unsigned int port_id)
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
	assert_unknown_family(fd, nlh0, 0x3e4);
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
	assert_unknown_family(fd, nlh0, 0x3e4);
	assert_unknown_family(fd, nlh0, GENL_MAX_ID + 1);
	assert_unknown_family(fd, nlh0, 0x1234);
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

	/* Malformed duplicate after learning must not overwrite dyn_fam1 */
	len = init_nlctrl_msg(&m, 0, ++seq, port_id, CTRL_CMD_NEWFAMILY, 2);
	append_id_attr(&m, &len, CTRL_ATTR_FAMILY_ID, 0x3e4);
	append_name_attr(&m, &len, CTRL_ATTR_FAMILY_NAME, "dyn_bad");
	append_attr(&m, &len, CTRL_ATTR_FAMILY_ID, NULL, 0);
	check_recvmsg_one(fd, 0, &m, len, "0", "CTRL_CMD_NEWFAMILY",
			  "[[{nla_len=6, nla_type=CTRL_ATTR_FAMILY_ID}, 0x3e4]"
			  ", [{nla_len=12, nla_type=CTRL_ATTR_FAMILY_NAME}"
			  ", \"dyn_bad\"], "
			  "{nla_len=4, nla_type=CTRL_ATTR_FAMILY_ID}]");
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

	/* 5. Bijective reassignment: rebinding "dyn_fam1" purges 0x3e4 */
	check_newfamily(fd, port_id, &seq, 2, 0x3e8, "dyn_fam1");
	assert_unknown_family(fd, nlh0, 0x3e4);
	assert_family_name(fd, nlh0, 0x3e8, "dyn_fam1");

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

	/* 9. Static GENL_ID_CTRL <-> "nlctrl" protection in both directions */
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

int
main(int argc, char **argv)
{
	skip_if_unavailable("/proc/self/fd/");

	int fd = create_nl_socket(NETLINK_GENERIC);
	void *const nlh0 = midtail_alloc(NLMSG_SPACE(sizeof(struct genlmsghdr)),
					 256);

	struct sockaddr_nl nladdr;
	socklen_t addrlen = sizeof(nladdr);
	if (getsockname(fd, (struct sockaddr *) &nladdr, &addrlen))
		perror_msg_and_fail("getsockname");

	const bool ctrl_only = argc == 2 && !strcmp(argv[1], "--nlctrl-only");
	if (!ctrl_only) {
		/* The initial dump must leave the test IDs unassigned. */
		for (uint16_t id = 0x3e0; id <= 0x3ee; ++id) {
			if (!genl_family_id_is_unused(fd, id))
				error_msg_and_skip("Generic Netlink ID %#x in use",
						   id);
		}
		if (!genl_family_id_is_unused(fd, GENL_MAX_ID))
			error_msg_and_skip("Generic Netlink ID %#x in use",
					   GENL_MAX_ID);
	}

	test_learn_before_initial_dump(fd, nlh0, nladdr.nl_pid, ctrl_only);
	if (!ctrl_only) {
		test_ignored_directions_and_sources(fd, nlh0, nladdr.nl_pid);
		test_truncated_messages_ignored(fd, nlh0, nladdr.nl_pid);
		test_malformed_nlctrl_ignored(fd, nlh0, nladdr.nl_pid);
		test_positive_learning(fd, nlh0, nladdr.nl_pid);
	}

	puts("+++ exited with 0 +++");
	return 0;
}
