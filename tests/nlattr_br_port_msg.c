/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2021 The strace developers.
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
	puts("+++ exited with 0 +++");
	return 0;
}
