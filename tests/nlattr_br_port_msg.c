/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"

#include <arpa/inet.h>
#include <stdio.h>
#include "test_nlattr.h"
#include <linux/if_bridge.h>
#include <linux/rtnetlink.h>

static void
init_br_port_msg(struct nlmsghdr *const nlh, const unsigned int msg_len)
{
	SET_STRUCT(struct nlmsghdr, nlh,
		.nlmsg_len = msg_len,
		.nlmsg_type = RTM_GETMDB,
		.nlmsg_flags = NLM_F_DUMP
	);

	struct br_port_msg *const msg = NLMSG_DATA(nlh);
	SET_STRUCT(struct br_port_msg, msg,
		.family = AF_UNIX,
		.ifindex = ifindex_lo()
	);
}

static void
print_br_port_msg(const unsigned int msg_len)
{
	printf("{nlmsg_len=%u, nlmsg_type=RTM_GETMDB, nlmsg_flags=NLM_F_DUMP"
	       ", nlmsg_seq=0, nlmsg_pid=0}, {family=AF_UNIX"
	       ", ifindex=" IFINDEX_LO_STR "}",
	       msg_len);
}

static void
print_mdb_entry(const char *const addr, const char *const proto)
{
	printf("{ifindex=0, state=MDB_TEMPORARY, flags=0, vid=7"
	       ", addr={%s, proto=htons(%s)}}", addr, proto);
}

static void
test_mdb_reply(const int fd)
{
	static const struct {
		unsigned int proto;
		const char *name;
		const char *addr;
	} cases[] = {
		{ .proto = ETH_P_IP, .name = "ETH_P_IP",
		  .addr = "u=inet_addr(\"239.1.2.3\")" },
		{ .proto = ETH_P_IPV6, .name = "ETH_P_IPV6",
		  .addr = "inet_pton(AF_INET6, \"ff02::1234\", &u)" },
		{ .name = "0", .addr = "u=01:00:5e:01:02:03" },
		{ .proto = 0xcafe, .name = "0xcafe" },
	};
	enum {
		HDR = NLMSG_SPACE(sizeof(struct br_port_msg)),
		ENTRY = HDR + 3 * NLA_HDRLEN,
		FULL = ENTRY + NLA_ALIGN(sizeof(struct br_mdb_entry)),
	};
	union {
		struct nlmsghdr nlh;
		char buf[FULL + NLA_HDRLEN + sizeof(uint32_t)];
	} msg;

	/* Only m68k has a distinguishable pre-v4.3 wire layout. */
	for (size_t i = 0; i < ARRAY_SIZE(cases) + 1
			       + 2 * (sizeof(struct br_mdb_entry) == 26); ++i) {
		const bool short_entry = i >= ARRAY_SIZE(cases);
		const bool legacy = i > ARRAY_SIZE(cases);
		const bool clipped = i == ARRAY_SIZE(cases) + 2;
		const bool timer = i == 0;
		const bool notification = i == 1;
		struct br_mdb_entry entry = { .vid = 7 };
		const unsigned int entry_len = legacy ? 24
			: short_entry ? sizeof(entry) - 1
			: timer ? sizeof(msg.buf) - ENTRY : sizeof(entry);
		const unsigned int len = ENTRY + entry_len;
		const unsigned int declared = len + (clipped ? 2 : 0);
		struct br_port_msg bpm = { .family = AF_BRIDGE };

		memset(&msg, 0, sizeof(msg));
		msg.nlh.nlmsg_len = declared;
		msg.nlh.nlmsg_type = notification ? RTM_DELMDB : RTM_NEWMDB;
		memcpy(msg.buf + NLMSG_HDRLEN, &bpm, sizeof(bpm));
		init_nlattr((void *) (msg.buf + HDR), declared - HDR, MDBA_MDB,
			    "", 0);
		init_nlattr((void *) (msg.buf + HDR + NLA_HDRLEN),
			    declared - HDR - NLA_HDRLEN, MDBA_MDB_ENTRY, "", 0);
		init_nlattr((void *) (msg.buf + ENTRY - NLA_HDRLEN),
			    NLA_HDRLEN + declared - ENTRY,
			    MDBA_MDB_ENTRY_INFO, "", 0);
		if (!short_entry) {
			entry.addr.proto = htons(cases[i].proto);
			switch (cases[i].proto) {
			case ETH_P_IP:
				inet_pton(AF_INET, "239.1.2.3",
					  &entry.addr.u.ip4);
				break;
			case ETH_P_IPV6:
				inet_pton(AF_INET6, "ff02::1234",
					  &entry.addr.u.ip6);
				break;
			case 0:
				memset(&entry.addr.u, 0xa5,
				       sizeof(entry.addr.u));
				memcpy(entry.addr.u.mac_addr,
				       "\x01\x00\x5e\x01\x02\x03", ETH_ALEN);
				break;
			default:
				fill_memory_ex(&entry.addr.u,
					       sizeof(entry.addr.u),
					       0xa0, sizeof(entry.addr.u));
				break;
			}
		}
		memcpy(msg.buf + ENTRY, &entry,
		       short_entry ? entry_len : sizeof(entry));
		if (legacy && !clipped) {
			const uint16_t proto = htons(ETH_P_IP);
			inet_pton(AF_INET, "239.1.2.3", msg.buf + ENTRY + 6);
			memcpy(msg.buf + ENTRY + 22, &proto, sizeof(proto));
		}
		if (timer)
			init_nlattr((void *) (msg.buf + FULL),
				    NLA_HDRLEN + sizeof(uint32_t),
				    MDBA_MDB_EATTR_TIMER, "", 0);

		const long rc = sendto(fd, &msg.nlh, len,
				       MSG_OOB | MSG_DONTWAIT, NULL, 0);
		printf("sendto(%d, [{nlmsg_len=%u, nlmsg_type=%s"
		       ", nlmsg_flags=0, nlmsg_seq=0, nlmsg_pid=0}"
		       ", {family=AF_BRIDGE, ifindex=0}"
		       ", [{nla_len=%u, nla_type=MDBA_MDB}"
		       ", [{nla_len=%u, nla_type=MDBA_MDB_ENTRY}"
		       ", [{nla_len=%u, nla_type=MDBA_MDB_ENTRY_INFO}, ",
		       fd, declared, notification ? "RTM_DELMDB" : "RTM_NEWMDB",
		       declared - HDR, declared - HDR - NLA_HDRLEN,
		       NLA_HDRLEN + declared - ENTRY);
		if (legacy && !clipped)
			printf("{ifindex=0, state=MDB_TEMPORARY"
			       ", addr={u=inet_addr(\"239.1.2.3\")"
			       ", proto=htons(ETH_P_IP)}}");
		else if (short_entry)
			print_quoted_hex(&entry, entry_len);
		else if (cases[i].addr)
			print_mdb_entry(cases[i].addr, cases[i].name);
		else {
			printf("{ifindex=0, state=MDB_TEMPORARY, flags=0, vid=7"
			       ", addr={u=");
			print_quoted_hex(&entry.addr.u, sizeof(entry.addr.u));
			printf(", proto=htons(%s /* ETH_P_??? */)}}",
			       cases[i].name);
		}
		if (timer)
			printf(", [{nla_len=8, nla_type=MDBA_MDB_EATTR_TIMER}"
			       ", 0]");
		printf("]]]], %u, MSG_OOB|MSG_DONTWAIT, NULL, 0) = %s\n",
		       len, sprintrc(rc));
	}
}

static void
test_mdb_requests(const int fd)
{
	static const struct {
		uint16_t type, flags;
		const char *type_name, *flags_name;
		int entry_size_delta;
		bool attrs, clipped, bad_addr;
	} cases[] = {
#define MDB_REQ(t, f, s, delta, has_attrs, is_clipped) \
	{ .type = (t), .type_name = #t, .flags = (f), .flags_name = (s), \
	  .entry_size_delta = (delta), .attrs = (has_attrs), \
	  .clipped = (is_clipped) }
		MDB_REQ(RTM_NEWMDB, NLM_F_REQUEST, "NLM_F_REQUEST", 0, true,
			false),
		MDB_REQ(RTM_DELMDB, NLM_F_REQUEST, "NLM_F_REQUEST", 0, true,
			false),
		MDB_REQ(RTM_DELMDB, NLM_F_REQUEST | NLM_F_BULK,
			"NLM_F_REQUEST|NLM_F_BULK", 0, true, false),
		{ .type = RTM_DELMDB, .type_name = "RTM_DELMDB",
		  .flags = NLM_F_REQUEST | NLM_F_BULK,
		  .flags_name = "NLM_F_REQUEST|NLM_F_BULK",
		  .attrs = true, .bad_addr = true },
		MDB_REQ(RTM_GETMDB, NLM_F_REQUEST, "NLM_F_REQUEST", 0, true,
			false),
		MDB_REQ(RTM_GETMDB, NLM_F_REQUEST, "NLM_F_REQUEST", -1, true,
			false),
		MDB_REQ(RTM_NEWMDB, NLM_F_REQUEST, "NLM_F_REQUEST", 1, true,
			false),
		MDB_REQ(RTM_NEWMDB, NLM_F_REQUEST, "NLM_F_REQUEST", -2, true,
			false),
		MDB_REQ(RTM_DELMDB, NLM_F_REQUEST, "NLM_F_REQUEST", -2, true,
			false),
		MDB_REQ(RTM_GETMDB, NLM_F_REQUEST, "NLM_F_REQUEST", -2, true,
			false),
		MDB_REQ(RTM_DELMDB, NLM_F_REQUEST | NLM_F_BULK,
			"NLM_F_REQUEST|NLM_F_BULK", -2, true, false),
		MDB_REQ(RTM_GETMDB, NLM_F_REQUEST, "NLM_F_REQUEST", 1, true,
			true),
		MDB_REQ(RTM_NEWMDB, NLM_F_REQUEST, "NLM_F_REQUEST", 1, true,
			true),
		MDB_REQ(RTM_GETMDB, NLM_F_REQUEST | NLM_F_DUMP,
			"NLM_F_REQUEST|NLM_F_DUMP", 0, false, false),
		MDB_REQ(RTM_GETMDB, NLM_F_REQUEST | NLM_F_DUMP,
			"NLM_F_REQUEST|NLM_F_DUMP", 0, true, false),
		MDB_REQ(RTM_GETMDB, NLM_F_REQUEST | NLM_F_ROOT,
			"NLM_F_REQUEST|NLM_F_ROOT", 0, true, false),
#undef MDB_REQ
	};
	enum {
		HDR = NLMSG_SPACE(sizeof(struct br_port_msg)),
		ADDR_OFFSET = offsetof(struct br_mdb_entry, addr),
	};
	const struct nlattr nested = { .nla_len = NLA_HDRLEN, .nla_type = 1 };
	const struct br_port_msg bpm = { .family = AF_BRIDGE };
	const struct br_mdb_entry bulk_entry = { .vid = 7 };
	struct br_mdb_entry entry = bulk_entry;
	char entry_buf[sizeof(entry) + 1] = { 0 };
	char bulk_buf[sizeof(entry)] = { 0 };
	char old_entry[24] = { 0 };
	enum { MAX_LEN = HDR + 3 * NLA_HDRLEN + NLA_ALIGN(sizeof(entry_buf)) };

	memcpy(entry.addr.u.mac_addr, "\x01\x00\x5e\x01\x02\x03", ETH_ALEN);
	memcpy(entry_buf, &entry, sizeof(entry));
	memcpy(bulk_buf, &bulk_entry, ADDR_OFFSET);
	const uint16_t proto = htons(ETH_P_IP);
	inet_pton(AF_INET, "239.1.2.3", old_entry + 6);
	memcpy(old_entry + 22, &proto, sizeof(proto));

	for (size_t i = 0; i < ARRAY_SIZE(cases); ++i) {
		union {
			struct nlmsghdr nlh;
			char buf[MAX_LEN];
		} msg = { 0 };
		const unsigned int size =
			sizeof(entry) + cases[i].entry_size_delta;
		const unsigned int offset = HDR + NLA_HDRLEN + NLA_ALIGN(size);
		const unsigned int len = cases[i].attrs
			? offset + 2 * NLA_HDRLEN : HDR;
		const unsigned int passed = cases[i].clipped
			? HDR + NLA_HDRLEN + sizeof(entry) : len;
		const bool dump = cases[i].type == RTM_GETMDB
			&& (cases[i].flags & NLM_F_DUMP);
		const bool legacy = sizeof(entry) == 26
			&& size == sizeof(old_entry);
		const bool bulk = cases[i].type == RTM_DELMDB
			&& (cases[i].flags & NLM_F_BULK);
		const char *const payload = legacy ? old_entry
			: bulk ? bulk_buf : entry_buf;
		const char *const schema = cases[i].type == RTM_GETMDB
			? "GET" : "SET";
		const unsigned int entry_type = cases[i].type == RTM_GETMDB
			? MDBA_GET_ENTRY : MDBA_SET_ENTRY;
		const unsigned int attrs_type = cases[i].type == RTM_GETMDB
			? MDBA_GET_ENTRY_ATTRS : MDBA_SET_ENTRY_ATTRS;

		msg.nlh.nlmsg_len = len;
		msg.nlh.nlmsg_type = cases[i].type;
		msg.nlh.nlmsg_flags = cases[i].flags;
		memcpy(msg.buf + NLMSG_HDRLEN, &bpm, sizeof(bpm));
		/* Inject a byte outside the MAC-sized prefix of the union. */
		bulk_buf[ADDR_OFFSET + sizeof(entry.addr.u) - 1] =
			cases[i].bad_addr ? '\x7f' : '\0';
		if (cases[i].attrs) {
			init_nlattr((void *) (msg.buf + HDR), NLA_HDRLEN + size,
				    entry_type, payload, size);
			init_nlattr((void *) (msg.buf + offset), 2 * NLA_HDRLEN,
				    attrs_type | NLA_F_NESTED,
				    &nested, sizeof(nested));
		}
		const long rc = sendto(fd, &msg.nlh, passed,
				       MSG_OOB | MSG_DONTWAIT, NULL, 0);
		printf("sendto(%d, [{nlmsg_len=%u, nlmsg_type=%s"
		       ", nlmsg_flags=%s, nlmsg_seq=0, nlmsg_pid=0}"
		       ", {family=AF_BRIDGE, ifindex=0}",
		       fd, len, cases[i].type_name, cases[i].flags_name);
		if (cases[i].attrs && dump) {
			printf(", ");
			print_quoted_hex(msg.buf + HDR,
					 MIN(len - HDR, DEFAULT_STRLEN));
			if (len - HDR > DEFAULT_STRLEN)
				printf("...");
		} else if (cases[i].clipped) {
			printf(", [{nla_len=%u, nla_type=MDBA_%s_ENTRY}, ",
			       NLA_HDRLEN + size, schema);
			print_quoted_hex(entry_buf, sizeof(entry));
			printf("]");
		} else if (cases[i].attrs) {
			printf(", [[{nla_len=%u, nla_type=MDBA_%s_ENTRY}, ",
			       NLA_HDRLEN + size, schema);
			if (size == sizeof(entry) && bulk) {
				printf("{ifindex=0, state=MDB_TEMPORARY"
				       ", flags=0, vid=7, addr=");
				print_quoted_hex(payload + ADDR_OFFSET,
						 sizeof(entry.addr));
				printf("}");
			} else if (size == sizeof(entry))
				print_mdb_entry("u=01:00:5e:01:02:03", "0");
			else if (legacy && !bulk && cases[i].type != RTM_GETMDB)
				printf("{ifindex=0, state=MDB_TEMPORARY"
				       ", addr={u=inet_addr(\"239.1.2.3\")"
				       ", proto=htons(ETH_P_IP)}}");
			else
				print_quoted_hex(payload, size);
			printf("], [{nla_len=%u"
			       ", nla_type=NLA_F_NESTED|MDBA_%s_ENTRY_ATTRS}, ",
			       2 * NLA_HDRLEN, schema);
			print_quoted_hex(&nested, sizeof(nested));
			printf("]]");
		}
		printf("], %u, MSG_OOB|MSG_DONTWAIT, NULL, 0) = %s\n",
		       passed, sprintrc(rc));
	}
}

static void
test_mdb_router(const int fd)
{
	enum {
		HDR = NLMSG_SPACE(sizeof(struct br_port_msg)),
		PORT_LEN = NLA_HDRLEN + sizeof(uint32_t),
		ROUTER_LEN = NLA_HDRLEN + PORT_LEN,
		LEN = HDR + ROUTER_LEN,
	};
	union {
		struct nlmsghdr nlh;
		char buf[LEN];
	} msg = {
		.nlh = { .nlmsg_len = LEN, .nlmsg_type = RTM_NEWMDB },
	};
	const struct br_port_msg bpm = { .family = AF_BRIDGE };
	const uint32_t ifindex = 0;
	memcpy(msg.buf + NLMSG_HDRLEN, &bpm, sizeof(bpm));
	init_nlattr((void *) (msg.buf + HDR), ROUTER_LEN, MDBA_ROUTER, "", 0);
	init_nlattr((void *) (msg.buf + HDR + NLA_HDRLEN), PORT_LEN,
		    MDBA_ROUTER_PORT, &ifindex, sizeof(ifindex));
	const long rc = sendto(fd, &msg, LEN, MSG_OOB | MSG_DONTWAIT, NULL, 0);
	printf("sendto(%d, [{nlmsg_len=%u, nlmsg_type=RTM_NEWMDB"
	       ", nlmsg_flags=0, nlmsg_seq=0, nlmsg_pid=0}"
	       ", {family=AF_BRIDGE, ifindex=0}"
	       ", [{nla_len=%u, nla_type=MDBA_ROUTER}"
	       ", [{nla_len=%u, nla_type=MDBA_ROUTER_PORT}, 0]]]"
	       ", %u, MSG_OOB|MSG_DONTWAIT, NULL, 0) = %s\n",
	       fd, (unsigned int) LEN, (unsigned int) ROUTER_LEN,
	       (unsigned int) PORT_LEN, (unsigned int) LEN, sprintrc(rc));
}

int
main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	const int fd = create_nl_socket(NETLINK_ROUTE);

	const unsigned int hdrlen = sizeof(struct br_port_msg);
	void *nlh0 = midtail_alloc(NLMSG_SPACE(hdrlen), NLA_HDRLEN + 4);

	static char pattern[4096];
	fill_memory_ex(pattern, sizeof(pattern), 'a', 'z' - 'a' + 1);

	const unsigned int nla_type = 0xffff & NLA_TYPE_MASK;
	char nla_type_str[256];
	sprintf(nla_type_str, "%#x /* MDBA_??? */", nla_type);
	TEST_NLATTR_(fd, nlh0, hdrlen,
		     init_br_port_msg, print_br_port_msg,
		     nla_type, nla_type_str,
		     4, pattern, 4,
		     print_quoted_hex(pattern, 4));

	test_mdb_reply(fd);
	test_mdb_requests(fd);
	test_mdb_router(fd);
	puts("+++ exited with 0 +++");
	return 0;
}
