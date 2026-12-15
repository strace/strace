/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2025 The strace developers.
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
static const unsigned int hdrlen = sizeof(struct inet_diag_req_v2);
static void *nlh0;
static char pattern[4096];

static void
init_inet_diag_req_v2(struct nlmsghdr *const nlh, const unsigned int msg_len)
{
	SET_STRUCT(struct nlmsghdr, nlh,
		.nlmsg_len = msg_len,
		.nlmsg_type = SOCK_DIAG_BY_FAMILY,
		.nlmsg_flags = NLM_F_REQUEST
	);

	struct inet_diag_req_v2 req = {
		.sdiag_family = AF_INET,
		.idiag_ext = 1 << (INET_DIAG_CONG - 1),
		.sdiag_protocol = IPPROTO_TCP,
		.idiag_states = 1 << TCP_CLOSE,
		.id.idiag_if = ifindex_lo(),
	};

	if (!inet_pton(AF_INET, address, req.id.idiag_src) ||
	    !inet_pton(AF_INET, address, req.id.idiag_dst))
		perror_msg_and_skip("inet_pton");
	/* Short-read fixtures can place the message at an unaligned address. */
	memcpy(NLMSG_DATA(nlh), &req, sizeof(req));
}

static void
print_inet_diag_req_v2(const unsigned int msg_len)
{
	printf("{nlmsg_len=%u, nlmsg_type=SOCK_DIAG_BY_FAMILY"
	       ", nlmsg_flags=NLM_F_REQUEST, nlmsg_seq=0, nlmsg_pid=0}"
	       ", {sdiag_family=AF_INET, sdiag_protocol=IPPROTO_TCP"
	       ", idiag_ext=1<<(INET_DIAG_CONG-1)"
	       ", idiag_states=1<<TCP_CLOSE"
	       ", id={idiag_sport=htons(0), idiag_dport=htons(0)"
	       ", idiag_src=inet_addr(\"%s\")"
	       ", idiag_dst=inet_addr(\"%s\")"
	       ", idiag_if=" IFINDEX_LO_STR
	       ", idiag_cookie=[0, 0]}}",
	       msg_len, address, address);
}

static void
test_unk_attrs(const int fd)
{
	static const struct strval16 unk_attrs[] = {
		{ ENUM_KNOWN(0, INET_DIAG_REQ_NONE) },
		{ ENUM_KNOWN(0x2, INET_DIAG_REQ_SK_BPF_STORAGES) },
		{ ARG_XLAT_UNKNOWN(0x4, "INET_DIAG_REQ_???") },
		{ ARG_XLAT_UNKNOWN(0x1ace, "INET_DIAG_REQ_???") },
	};
	static const char buf[4] = { 0xde, 0xad, 0xfa, 0xce };

	for (size_t i = 0; i < ARRAY_SIZE(unk_attrs); i++) {
		TEST_NLATTR_(fd, nlh0, hdrlen,
			     init_inet_diag_req_v2, print_inet_diag_req_v2,
			     unk_attrs[i].val, unk_attrs[i].str,
			     sizeof(buf), buf, sizeof(buf),
			     print_quoted_hex(buf, sizeof(buf)));
	}
}

static void
test_inet_diag_bc_op(const int fd)
{
	static const struct inet_diag_bc_op op = {
		.code = INET_DIAG_BC_S_COND,
		.yes = 0xaf,
		.no = 0xafcd
	};
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_inet_diag_req_v2, print_inet_diag_req_v2,
			   INET_DIAG_REQ_BYTECODE, pattern, op,
			   printf("{code=INET_DIAG_BC_S_COND");
			   printf(", ");
			   PRINT_FIELD_U(op, yes);
			   printf(", ");
			   PRINT_FIELD_U(op, no);
			   printf("}"));
}

static void
print_inet_diag_bc_op(const char *const code, unsigned int size)
{
	printf("{code=%s, yes=%u, no=0}, ", code, size);
}

static void
test_inet_diag_bc_s_cond(const int fd)
{
	static const struct inet_diag_bc_op op = {
		.code = INET_DIAG_BC_S_COND,
		.yes = sizeof(op)
		       + NLA_ALIGN(sizeof(struct inet_diag_hostcond)),
	};
	static const struct inet_diag_hostcond cond = {
		.family = AF_UNSPEC,
		.prefix_len = 0xad,
		.port = -1
	};
	char buf[sizeof(op) + NLA_ALIGN(sizeof(cond))] = { 0 };
	memcpy(buf, &op, sizeof(op));

	const unsigned int plen = sizeof(cond) - 1 > DEFAULT_STRLEN ?
		sizeof(op) + DEFAULT_STRLEN : sizeof(op) + sizeof(cond) - 1;
	memcpy(buf + sizeof(op), &pattern, sizeof(cond));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    plen, buf, plen,
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    print_quoted_hex(buf + sizeof(op), plen - sizeof(op)));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(op) + sizeof(cond) - 1,
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    printf("%p", RTA_DATA(TEST_NLATTR_nla) + sizeof(op)));

	memcpy(buf + sizeof(op), &cond, sizeof(cond));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf),
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    printf("{family=AF_UNSPEC");
		    printf(", ");
		    PRINT_FIELD_U(cond, prefix_len);
		    printf(", ");
		    PRINT_FIELD_D(cond, port);
		    printf("}"));
}

static void
print_inet_diag_hostcond(const char *const family)
{
	printf("{family=%s, prefix_len=0, port=0, ", family);
}

static void
test_in_addr(const int fd)
{
	static const struct inet_diag_bc_op op = {
		.code = INET_DIAG_BC_S_COND,
		.yes = sizeof(op) + NLA_ALIGN(sizeof(struct inet_diag_hostcond))
		       + sizeof(struct in_addr),
	};
	static const struct inet_diag_hostcond cond = {
		.family = AF_INET,
	};
	struct in_addr addr;
	if (!inet_pton(AF_INET, address, &addr))
		perror_msg_and_skip("inet_pton");

	char buf[sizeof(op) + NLA_ALIGN(sizeof(cond)) + sizeof(addr)] = { 0 };
	memcpy(buf, &op, sizeof(op));
	memcpy(buf + sizeof(op), &cond, sizeof(cond));

	const unsigned int plen = sizeof(op) + sizeof(cond) + sizeof(addr) - 1;
	memcpy(buf + sizeof(op) + sizeof(cond), &pattern, sizeof(addr));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    plen, buf, plen,
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    print_quoted_hex(buf + sizeof(op), plen - sizeof(op)));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, plen,
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    print_inet_diag_hostcond("AF_INET");
		    printf("addr=%p}",
			   RTA_DATA(TEST_NLATTR_nla)
			   + sizeof(op) + sizeof(cond)));

	memcpy(buf + sizeof(op) + sizeof(cond), &addr, sizeof(addr));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf),
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    print_inet_diag_hostcond("AF_INET");
		    printf("addr=inet_addr(\"%s\")}", address));
}

static void
test_in6_addr(const int fd)
{
	const char address6[] = "12:34:56:78:90:ab:cd:ef";
	static const struct inet_diag_bc_op op = {
		.code = INET_DIAG_BC_S_COND,
		.yes = sizeof(op) + NLA_ALIGN(sizeof(struct inet_diag_hostcond))
		       + sizeof(struct in6_addr),
	};
	static const struct inet_diag_hostcond cond = {
		.family = AF_INET6,
	};
	struct in6_addr addr;
	if (!inet_pton(AF_INET6, address6, &addr))
		perror_msg_and_skip("inet_pton");

	char buf[sizeof(op) + NLA_ALIGN(sizeof(cond)) + sizeof(addr)] = { 0 };
	memcpy(buf, &op, sizeof(op));
	memcpy(buf + sizeof(op), &cond, sizeof(cond));

	const unsigned int plen = sizeof(op) + sizeof(cond) + sizeof(addr) - 1;
	memcpy(buf + sizeof(op) + sizeof(cond), &pattern, sizeof(addr));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    plen, buf, plen,
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    print_quoted_hex(buf + sizeof(op), plen - sizeof(op)));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, plen,
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    print_inet_diag_hostcond("AF_INET6");
		    printf("addr=%p}",
			   RTA_DATA(TEST_NLATTR_nla)
			   + sizeof(op) + sizeof(cond)));

	memcpy(buf + sizeof(op) + sizeof(cond), &addr, sizeof(addr));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf),
		    print_inet_diag_bc_op("INET_DIAG_BC_S_COND", op.yes);
		    print_inet_diag_hostcond("AF_INET6");
		    printf("inet_pton(AF_INET6, \"%s\", &addr)}", address6));
}

static void
test_inet_diag_bc_dev_cond(const int fd)
{
	static const struct inet_diag_bc_op op = {
		.code = INET_DIAG_BC_DEV_COND,
		.yes = sizeof(op) + sizeof(uint32_t),
	};
	const uint32_t ifindex = ifindex_lo();
	char buf[sizeof(op) + sizeof(ifindex)];
	memcpy(buf, &op, sizeof(op));
	memcpy(buf + sizeof(op), pattern, sizeof(ifindex));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf) - 1, buf, sizeof(buf) - 1,
		    print_inet_diag_bc_op("INET_DIAG_BC_DEV_COND", op.yes);
		    print_quoted_hex(pattern, sizeof(ifindex) - 1));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf) - 1,
		    print_inet_diag_bc_op("INET_DIAG_BC_DEV_COND", op.yes);
		    printf("%p", RTA_DATA(TEST_NLATTR_nla) + sizeof(op)));

	memcpy(buf + sizeof(op), &ifindex, sizeof(ifindex));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf),
		    print_inet_diag_bc_op("INET_DIAG_BC_DEV_COND", op.yes);
		    printf(IFINDEX_LO_STR));
}

static void
test_inet_diag_bc_s_le(const int fd)
{
	static const struct inet_diag_bc_op op[] = {
		{
			.code = INET_DIAG_BC_S_LE,
			.yes = 2 * sizeof(struct inet_diag_bc_op),
		},
		{
			.code = 0x9,
			.yes = 0xaf,
			.no = 0xafcd
		}
	};

	char buf[sizeof(op)];
	memcpy(buf, op, sizeof(op[0]));
	memcpy(buf + sizeof(op[0]), pattern, sizeof(op[1]));

	const unsigned int plen = sizeof(op[1]) - 1 > DEFAULT_STRLEN ?
		sizeof(op[0]) + DEFAULT_STRLEN : sizeof(buf) - 1;
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    plen, buf, plen,
		    print_inet_diag_bc_op("INET_DIAG_BC_S_LE", op[0].yes);
		    print_quoted_hex(buf + sizeof(op[0]), plen - sizeof(op[0])));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf) - 1,
		    print_inet_diag_bc_op("INET_DIAG_BC_S_LE", op[0].yes);
		    printf("%p", RTA_DATA(TEST_NLATTR_nla) + sizeof(op[0])));

	memcpy(buf + sizeof(op[0]), &op[1], sizeof(op[1]));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf),
		    print_inet_diag_bc_op("INET_DIAG_BC_S_LE", op[0].yes);
		    printf("{port=%u, unused=\"\\x09\\xaf\"}", op[1].no));
}

static void
test_inet_diag_bc_mark_cond(const int fd)
{
	static const struct inet_diag_bc_op op = {
		.code = INET_DIAG_BC_MARK_COND,
		.yes = sizeof(op) + sizeof(struct inet_diag_markcond),
	};
	static const struct inet_diag_markcond markcond = {
		.mark = 0xafbcafcd,
		.mask = 0xbafaacda
	};
	char buf[sizeof(op) + sizeof(markcond)];
	memcpy(buf, &op, sizeof(op));
	memcpy(buf + sizeof(op), pattern, sizeof(markcond));

	const unsigned int plen = sizeof(markcond) - 1 > DEFAULT_STRLEN ?
		sizeof(markcond) + DEFAULT_STRLEN : sizeof(buf) - 1;
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    plen, buf, plen,
		    print_inet_diag_bc_op("INET_DIAG_BC_MARK_COND", op.yes);
		    print_quoted_hex(buf + sizeof(op), plen - sizeof(op)));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf) - 1,
		    print_inet_diag_bc_op("INET_DIAG_BC_MARK_COND", op.yes);
		    printf("%p", RTA_DATA(TEST_NLATTR_nla) + sizeof(op)));

	memcpy(buf + sizeof(op), &markcond, sizeof(markcond));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf),
		    print_inet_diag_bc_op("INET_DIAG_BC_MARK_COND", op.yes);
		    printf("{");
		    PRINT_FIELD_U(markcond, mark);
		    printf(", ");
		    PRINT_FIELD_U(markcond, mask);
		    printf("}"));
}

static void
test_inet_diag_bc_nop(const int fd)
{
	static const struct inet_diag_bc_op op = {
		.code = INET_DIAG_BC_AUTO,
	};
	char buf[sizeof(op) + 4];
	memcpy(buf, &op, sizeof(op));
	memcpy(buf + sizeof(op), pattern, 4);

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE,
		    sizeof(buf), buf, sizeof(buf),
		    print_inet_diag_bc_op("INET_DIAG_BC_AUTO", op.yes);
		    print_quoted_hex(buf + sizeof(op),
				     sizeof(buf) - sizeof(op)));
}

static void
test_oversized_bytecode_operands(const int fd)
{
	static const unsigned char extra[] = { 0xde, 0xad, 0xfa, 0xce };
	static const struct inet_diag_bc_op port = { .no = 12345 };
	static const uint64_t cgroup_id = 42;
	static const uint32_t ifindex = 1;
	static const struct inet_diag_markcond mark = { .mark = 1, .mask = 1 };
	static const struct inet_diag_hostcond ipv4 = { .family = AF_INET };
	static const struct inet_diag_hostcond ipv6 = { .family = AF_INET6 };
	static const struct {
		struct strval32 code;
		const void *value;
		size_t value_len;
		size_t addr_len;
	} cases[] = {
		{ .code = { ARG_STR(INET_DIAG_BC_S_EQ) },
		  .value = &port, .value_len = sizeof(port) },
		{ .code = { ARG_STR(INET_DIAG_BC_D_EQ) },
		  .value = &port, .value_len = sizeof(port) },
		{ .code = { ARG_STR(INET_DIAG_BC_CGROUP_COND) },
		  .value = &cgroup_id, .value_len = sizeof(cgroup_id) },
		{ .code = { ARG_STR(INET_DIAG_BC_DEV_COND) },
		  .value = &ifindex, .value_len = sizeof(ifindex) },
		{ .code = { ARG_STR(INET_DIAG_BC_MARK_COND) },
		  .value = &mark, .value_len = sizeof(mark) },
		{ .code = { ARG_STR(INET_DIAG_BC_S_COND) },
		  .value = &ipv4, .value_len = sizeof(ipv4),
		  .addr_len = sizeof(struct in_addr) },
		{ .code = { ARG_STR(INET_DIAG_BC_D_COND) },
		  .value = &ipv6, .value_len = sizeof(ipv6),
		  .addr_len = sizeof(struct in6_addr) },
	};
	static const struct inet_diag_bc_op nop = {
		.code = INET_DIAG_BC_NOP, .yes = sizeof(nop),
	};

	for (size_t i = 0; i < ARRAY_SIZE(cases); ++i) {
		const size_t value_len = cases[i].value_len;
		const size_t addr_len = cases[i].addr_len;
		const size_t operand_len =
			NLA_ALIGN(value_len + addr_len) + sizeof(extra);
		const struct inet_diag_bc_op op = {
			.code = cases[i].code.val,
			.yes = sizeof(op) + operand_len,
			.no = sizeof(op) + operand_len + sizeof(nop),
		};
		unsigned char bc[sizeof(op) + NLA_ALIGN(sizeof(ipv6))
				 + sizeof(struct in6_addr) + sizeof(extra)
				 + sizeof(nop)] = { 0 };
		memcpy(bc, &op, sizeof(op));
		memcpy(bc + sizeof(op), cases[i].value, value_len);
		memset(bc + sizeof(op) + value_len, 0, addr_len);
		memcpy(bc + sizeof(op) + value_len + addr_len, extra,
		       sizeof(extra));
		memcpy(bc + op.yes, &nop, sizeof(nop));

		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_inet_diag_req_v2, print_inet_diag_req_v2,
			    INET_DIAG_REQ_BYTECODE, op.no, bc, op.no,
			    printf("[[{code=%s, yes=%u, no=%u}, ",
				   cases[i].code.str, op.yes, op.no);
			    print_quoted_hex(bc + sizeof(op), operand_len);
			    printf("], {code=INET_DIAG_BC_NOP, yes=4, no=0}]"));
	}
}

static void
test_bytecode_sequence(const int fd)
{
	static const struct strval32 ops[] = {
		{ ARG_STR(INET_DIAG_BC_S_EQ) }, { ARG_STR(INET_DIAG_BC_D_EQ) },
		{ ARG_STR(INET_DIAG_BC_S_GE) }, { ARG_STR(INET_DIAG_BC_D_GE) },
		{ ARG_STR(INET_DIAG_BC_S_LE) }, { ARG_STR(INET_DIAG_BC_D_LE) },
	};
	for (size_t i = 0; i < ARRAY_SIZE(ops); ++i) {
		const struct {
			struct inet_diag_bc_op op, port, cgroup;
			unsigned char id[8];
		} bc = {
			.op = { .code = ops[i].val, .yes = 8, .no = 24 },
			.port = { .no = 12345 },
			.cgroup = { .code = INET_DIAG_BC_CGROUP_COND,
				    .yes = 12, .no = 16 },
			.id = { [BE_LE(7, 0)] = 42 },
		};
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_inet_diag_req_v2, print_inet_diag_req_v2,
			    INET_DIAG_REQ_BYTECODE, sizeof(bc), &bc, sizeof(bc),
			    printf("[[{code=%s, yes=8, no=24}, 12345], "
				   "[{code=INET_DIAG_BC_CGROUP_COND, "
				   "yes=12, no=16}, 42]]", ops[i].str));
	}

	static const struct inet_diag_bc_op nop = {
		.code = INET_DIAG_BC_NOP, .yes = sizeof(nop),
	};
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE, 2 * sizeof(nop), &nop, sizeof(nop),
		    printf("[{code=INET_DIAG_BC_NOP, yes=4, no=0}"
			   ", ... /* %p */]",
			   RTA_DATA(TEST_NLATTR_nla) + sizeof(nop)));
}

static void
test_clipped_bytecode(const int fd)
{
	static const struct inet_diag_bc_op bc[] = {
		{ .code = INET_DIAG_BC_NOP, .yes = sizeof(bc[0]) },
		{ .code = INET_DIAG_BC_S_EQ, .yes = 2 * sizeof(bc[0]),
		  .no = 3 * sizeof(bc[0]) },
		{ .no = 12345 },
	};
	static const unsigned int available[] = {
		sizeof(bc[0]),
		sizeof(bc) - sizeof(bc[2].no),
	};

	for (size_t i = 0; i < ARRAY_SIZE(available); ++i) {
		TEST_NLATTR_EX_(fd, nlh0, hdrlen,
				init_inet_diag_req_v2, print_inet_diag_req_v2,
				INET_DIAG_REQ_BYTECODE,
				"INET_DIAG_REQ_BYTECODE",
				sizeof(bc), available[i], bc, available[i],
				print_quoted_hex(bc, available[i]));
	}
}

static void
test_undersized_bytecode_spans(const int fd)
{
	static const struct inet_diag_bc_op port[] = {
		{ .code = INET_DIAG_BC_NOP, .yes = sizeof(port[0]) },
		{ .code = INET_DIAG_BC_S_EQ, .yes = sizeof(port[0]) },
		/* A port operand that would also look like a valid NOP. */
		{ .code = INET_DIAG_BC_NOP, .yes = sizeof(port[0]), .no = 42 },
	};
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE, sizeof(port) - sizeof(port[0]),
		    port + 1, sizeof(port) - sizeof(port[0]),
		    print_inet_diag_bc_op("INET_DIAG_BC_S_EQ", port[1].yes);
		    print_quoted_hex(port + 2, sizeof(port[2])));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE, sizeof(port), port, sizeof(port),
		    printf("[{code=INET_DIAG_BC_NOP, yes=4, no=0}, [");
		    print_inet_diag_bc_op("INET_DIAG_BC_S_EQ", port[1].yes);
		    print_quoted_hex(port + 2, sizeof(port[2]));
		    printf("]]"));

	static const struct inet_diag_hostcond cond = { .family = AF_INET6 };
	static const struct inet_diag_bc_op host = {
		.code = INET_DIAG_BC_D_COND,
		.yes = sizeof(host) + NLA_ALIGN(sizeof(cond)),
	};
	char buf[sizeof(host) + NLA_ALIGN(sizeof(cond)) + sizeof(port[0])] =
		{ 0 };
	memcpy(buf, &host, sizeof(host));
	memcpy(buf + sizeof(host), &cond, sizeof(cond));
	memcpy(buf + host.yes, port, sizeof(port[0]));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_inet_diag_req_v2, print_inet_diag_req_v2,
		    INET_DIAG_REQ_BYTECODE, sizeof(buf), buf, sizeof(buf),
		    print_inet_diag_bc_op("INET_DIAG_BC_D_COND", host.yes);
		    print_quoted_hex(buf + sizeof(host),
				     sizeof(buf) - sizeof(host)));
}

static void
test_inet_diag_proto(const int fd)
{
	static const struct strval32 protos[] = {
		{ 0, "IPPROTO_IP" },
		{ 3, "0x3 /* IPPROTO_??? */" },
		{ 6, "IPPROTO_TCP" },
		{ 144, "IPPROTO_AGGFRAG" },
		{ 145, "0x91 /* IPPROTO_??? */" },
		{ 256, "IPPROTO_SMC" },
		{ 257, "0x101 /* IPPROTO_??? */" },
		{ 262, "IPPROTO_MPTCP" },
		{ 0xcafeface, "0xcafeface /* IPPROTO_??? */" },
	};

	for (size_t i = 0; i < ARRAY_SIZE(protos); i++) {
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_inet_diag_req_v2, print_inet_diag_req_v2,
			    INET_DIAG_REQ_PROTOCOL,
			    sizeof(uint32_t), &protos[i].val, sizeof(uint32_t),
			    printf("%s", protos[i].str));
	}

	const uint32_t proto = IPPROTO_RAW;

	/* The declared payload extends beyond the message. */
	TEST_NLATTR_EX_(fd, nlh0, hdrlen,
			init_inet_diag_req_v2, print_inet_diag_req_v2,
			INET_DIAG_REQ_PROTOCOL, "INET_DIAG_REQ_PROTOCOL",
			sizeof(uint64_t), sizeof(proto), &proto, sizeof(proto),
			print_quoted_hex(&proto, sizeof(proto)));

	/* Only a four-byte INET_DIAG_REQ_PROTOCOL is valid. */
	static const uint8_t malformed[sizeof(uint64_t)] = { IPPROTO_RAW };
	for (unsigned int len = 1; len <= sizeof(malformed); ++len) {
		if (len == sizeof(proto))
			continue;
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_inet_diag_req_v2, print_inet_diag_req_v2,
			    INET_DIAG_REQ_PROTOCOL, len, malformed, len,
			    print_quoted_hex(malformed, len));
	}
}

int
main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	int fd = create_nl_socket(NETLINK_SOCK_DIAG);
	nlh0 = midtail_alloc(NLMSG_SPACE(hdrlen), NLA_HDRLEN +
			sizeof(struct inet_diag_bc_op) +
				sizeof(struct inet_diag_hostcond) +
				sizeof(struct in6_addr) + DEFAULT_STRLEN);
	fill_memory_ex(pattern, sizeof(pattern), 'a', 'z' - 'a' + 1);

	test_unk_attrs(fd);
	test_inet_diag_bc_op(fd);
	test_inet_diag_bc_s_cond(fd);
	test_in_addr(fd);
	test_in6_addr(fd);
	test_inet_diag_bc_dev_cond(fd);
	test_inet_diag_bc_s_le(fd);
	test_inet_diag_bc_mark_cond(fd);
	test_inet_diag_bc_nop(fd);
	test_oversized_bytecode_operands(fd);
	test_bytecode_sequence(fd);
	test_clipped_bytecode(fd);
	test_undersized_bytecode_spans(fd);
	test_inet_diag_proto(fd);

	printf("+++ exited with 0 +++\n");
	return 0;
}
