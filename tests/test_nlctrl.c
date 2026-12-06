/*
 * Helpers for injected Generic Netlink controller tests.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#define TEST_GENL_FAMILY_ID_CHECK
#include "test_netlink.h"
#include "test_nlctrl.h"
#include "msghdr.h"
#include "xmalloc.h"

#include <stdarg.h>
#include <stdlib.h>

int
setup_nlctrl_socket(unsigned int *const port_id)
{
	skip_if_unavailable("/proc/self/fd/");

	const int fd = create_nl_socket(NETLINK_GENERIC);
	struct sockaddr_nl nladdr;
	socklen_t addrlen = sizeof(nladdr);
	if (getsockname(fd, (struct sockaddr *) &nladdr, &addrlen))
		perror_msg_and_fail("getsockname");

	*port_id = nladdr.nl_pid;
	return fd;
}

void
require_unused_family_ids(const int fd, const uint16_t *const ids,
			  const size_t count)
{
	/* The initial dump must leave the test IDs unassigned. */
	for (size_t i = 0; i < count; ++i) {
		if (!genl_family_id_is_unused(fd, ids[i]))
			error_msg_and_skip("Generic Netlink ID %#x in use", ids[i]);
	}
}

unsigned int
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

struct nlattr *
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

void
append_id_attr(struct dyn_msg_buf *const m, unsigned int *const msg_len,
	       const uint16_t type, const uint16_t id)
{
	append_attr(m, msg_len, type, &id, sizeof(id));
}

void
append_name_attr(struct dyn_msg_buf *const m, unsigned int *const msg_len,
		 const uint16_t type, const char *const name)
{
	append_attr(m, msg_len, type, name, strlen(name) + 1);
}

void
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

	/*
	 * Return-value injection leaves the prefilled receive buffers intact,
	 * so the fixture controls the reply without changing the registry.
	 */
	ssize_t ret = recvmsg(fd, &mh, call_flags);
	if (ret != 4096)
		error_msg_and_fail("recvmsg returned %zd (expected 4096)", ret);
}

void
inject_recvmsg(const int fd, struct sockaddr_nl *const from,
	       const socklen_t namelen, const struct iovec *const iov,
	       const size_t iovlen)
{
	inject_recvmsg_flags(fd, from, namelen, iov, iovlen, 0, MSG_DONTWAIT);
}

void
check_recvmsg_addr(const int fd, struct sockaddr_nl *const from,
		   const socklen_t namelen, const struct dyn_msg_buf *const m,
		   const unsigned int iov_len, const char *const flags_str,
		   const char *const cmd_str, const char *const attrs_fmt, ...)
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
	va_list ap;
	va_start(ap, attrs_fmt);
	vprintf(attrs_fmt, ap);
	va_end(ap);
	printf("], iov_len=%u}], msg_iovlen=1, msg_controllen=0"
	       ", msg_flags=0}, " XLAT_FMT ") = 4096 (INJECTED)\n",
	       iov_len, XLAT_ARGS(MSG_DONTWAIT));
}

void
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

void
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

void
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
void
check_recvfrom_id_name(const int fd, const struct dyn_msg_buf *const m,
		       const unsigned int buf_len,
		       struct sockaddr_nl *const from,
		       const uint16_t id, const char *const name)
{
	check_recvfrom_flags_id_name(fd, m, buf_len, MSG_DONTWAIT,
				     "MSG_DONTWAIT", from, id, name);
}

void
assert_family_name(const int fd, void *const nlh0, const uint16_t id,
		   const char *const exp_type_str)
{
	/* A follow-up send tests the cached mapping, not the reply's output. */
	struct genlmsghdr hdr = { .cmd = 1, .version = 1 };

	TEST_NETLINK_(fd, nlh0, id, exp_type_str, 0, "0",
		      sizeof(hdr), &hdr, sizeof(hdr),
		      printf("{cmd=0x1, version=1}"));
}

void
assert_unknown_family(const int fd, void *const nlh0, const uint16_t id)
{
	char *type_str = xasprintf("%#x /* GENERIC_FAMILY_??? */", id);

	assert_family_name(fd, nlh0, id, type_str);
	free(type_str);
}
