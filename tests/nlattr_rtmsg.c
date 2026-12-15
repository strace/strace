/*
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"

#include <stdio.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#define TEST_NLATTR_MSG_FLAGS (MSG_OOB | MSG_DONTWAIT)
#define TEST_NLATTR_MSG_FLAGS_STR "MSG_OOB|MSG_DONTWAIT"
#include "test_nlattr.h"
#include <linux/ip.h>
#include <linux/rtnetlink.h>

#if !defined HAVE_MEMPCPY
# undef mempcpy
# define mempcpy strace_mempcpy
static void *
mempcpy(void *dest, const void *src, size_t n)
{
	memcpy(dest, src, n);

	return dest + n;
}
#endif

static void
print_quoted_hex_ellipsis(const void *const instr, const size_t len)
{
	const unsigned char *str = instr;

	printf("\"");
	for (size_t i = 0; i < MIN(len, DEFAULT_STRLEN); ++i)
		printf("\\x%02x", str[i]);
	printf("\"");
	if (len > DEFAULT_STRLEN)
		printf("...");
}

#define LWTUNNEL_ENCAP_NONE 0

#define DEF_NLATTR_RTMSG_FUNCS(sfx_, af_)				\
	static void							\
	init_##sfx_(struct nlmsghdr *const nlh, const unsigned int msg_len) \
	{								\
		SET_STRUCT(struct nlmsghdr, nlh,			\
			.nlmsg_len = msg_len,				\
			.nlmsg_type = RTM_GETROUTE,			\
			.nlmsg_flags = NLM_F_DUMP			\
		);							\
									\
		struct rtmsg *const msg = NLMSG_DATA(nlh);		\
		SET_STRUCT(struct rtmsg, msg,				\
			.rtm_family = (af_),				\
			.rtm_tos = IPTOS_LOWDELAY,			\
			.rtm_table = RT_TABLE_DEFAULT,			\
			.rtm_protocol = RTPROT_KERNEL,			\
			.rtm_scope = RT_SCOPE_UNIVERSE,			\
			.rtm_type = RTN_LOCAL,				\
			.rtm_flags = RTM_F_NOTIFY			\
		);							\
	}								\
									\
	static void							\
	print_##sfx_(const unsigned int msg_len)			\
	{								\
		printf("{nlmsg_len=%u, nlmsg_type=RTM_GETROUTE"		\
		       ", nlmsg_flags=NLM_F_DUMP"			\
		       ", nlmsg_seq=0, nlmsg_pid=0}, {rtm_family=" #af_	\
		       ", rtm_dst_len=0, rtm_src_len=0"			\
		       ", rtm_tos=IPTOS_LOWDELAY"			\
		       ", rtm_table=RT_TABLE_DEFAULT"			\
		       ", rtm_protocol=RTPROT_KERNEL"			\
		       ", rtm_scope=RT_SCOPE_UNIVERSE"			\
		       ", rtm_type=RTN_LOCAL"				\
		       ", rtm_flags=RTM_F_NOTIFY}",			\
		       msg_len);					\
	}								\
	/* End of DEF_NLATTR_RTMSG_FUNCS */

DEF_NLATTR_RTMSG_FUNCS(rtmsg, AF_UNIX)
DEF_NLATTR_RTMSG_FUNCS(rtmsg_inet, AF_INET)
DEF_NLATTR_RTMSG_FUNCS(rtmsg_inet6, AF_INET6)

static uint8_t route_family;
static uint8_t route_type;
static bool route_request;
static struct strval32 route_msg_type = { ARG_STR(RTM_NEWROUTE) };

static void
init_route_expiry(struct nlmsghdr *nlh, unsigned int len)
{
	SET_STRUCT(struct nlmsghdr, nlh,
		   .nlmsg_len = len, .nlmsg_type = route_msg_type.val,
		   .nlmsg_flags = route_request ? NLM_F_REQUEST : 0);
	struct rtmsg *rtm = NLMSG_DATA(nlh);
	SET_STRUCT(struct rtmsg, rtm,
		   .rtm_family = route_family, .rtm_type = route_type);
}

static void
print_route_expiry(unsigned int len)
{
	printf("{nlmsg_len=%u, nlmsg_type=%s, nlmsg_flags=%s"
	       ", nlmsg_seq=0, nlmsg_pid=0}, {rtm_family=",
	       len, route_msg_type.str, route_request ? "NLM_F_REQUEST" : "0");
	if (route_family == AF_INET)
		printf("AF_INET");
	else if (route_family == AF_INET6)
		printf("AF_INET6");
	else if (route_family == RTNL_FAMILY_IPMR)
		printf("RTNL_FAMILY_IPMR");
	else if (route_family == RTNL_FAMILY_IP6MR)
		printf("RTNL_FAMILY_IP6MR");
	else
		printf("%#x /* AF_??? */", route_family);
	printf(", rtm_dst_len=0, rtm_src_len=0, rtm_tos=0"
	       ", rtm_table=RT_TABLE_UNSPEC, rtm_protocol=RTPROT_UNSPEC"
	       ", rtm_scope=RT_SCOPE_UNIVERSE, rtm_type=%s, rtm_flags=0}",
	       route_type == RTN_MULTICAST ? "RTN_MULTICAST" :
	       route_type == RTN_UNICAST ? "RTN_UNICAST" : "RTN_UNSPEC");
}

static void
test_route_expiry(int fd, void *nlh0, unsigned int hdrlen)
{
	static const uint32_t lifetime = 12345;
	static const uint64_t ticks = UINT64_C(0x100000001);
	char multipath[RTNH_ALIGN(sizeof(struct rtnexthop)) + NLA_HDRLEN
		       + sizeof(lifetime)] = { 0 };
	const struct rtnexthop nh = { .rtnh_len = sizeof(multipath) };
	const unsigned int nh_len = RTNH_ALIGN(sizeof(nh));

	memcpy(multipath, &nh, sizeof(nh));
	memcpy(multipath + nh_len + NLA_HDRLEN, &lifetime, sizeof(lifetime));

	route_family = AF_INET6;
	route_request = true;
	static const struct strval32 requests[] = {
		{ ARG_STR(RTM_NEWROUTE) }, { ARG_STR(RTM_DELROUTE) },
	};
	for (size_t i = 0; i < ARRAY_SIZE(requests); ++i) {
		route_msg_type = requests[i];
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_route_expiry, print_route_expiry,
			    RTA_EXPIRES, sizeof(lifetime), &lifetime,
			    sizeof(lifetime), printf("%" PRIu32, lifetime));
		TEST_NLATTR(fd, nlh0, hdrlen,
			    init_route_expiry, print_route_expiry,
			    RTA_EXPIRES, sizeof(ticks), &ticks, sizeof(ticks),
			    print_quoted_hex(&ticks, sizeof(ticks)));
		TEST_NLATTR_EX_(fd, nlh0, hdrlen,
				init_route_expiry, print_route_expiry,
				RTA_EXPIRES, "RTA_EXPIRES", 8, sizeof(lifetime),
				&lifetime, sizeof(lifetime),
				print_quoted_hex(&lifetime, sizeof(lifetime)));
		/* Neither a complete nor a clipped nexthop expiry is typed. */
		for (unsigned int size = sizeof(lifetime);
		     size <= sizeof(ticks);
		     size += sizeof(lifetime)) {
			const struct nlattr expires = {
				.nla_type = RTA_EXPIRES,
				.nla_len = NLA_HDRLEN + size,
			};
			memcpy(multipath + nh_len, &expires, sizeof(expires));
			TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry,
				    print_route_expiry, RTA_MULTIPATH,
				    sizeof(multipath), multipath,
				    sizeof(multipath),
				    printf("[{rtnh_len=%u, rtnh_flags=0"
					   ", rtnh_hops=0, rtnh_ifindex=0}, "
					   "[{nla_len=%u, nla_type=RTA_EXPIRES"
					   "}, ", nh.rtnh_len, expires.nla_len);
				    print_quoted_hex(&lifetime,
						     sizeof(lifetime));
				    printf("]]"));
		}
	}

	route_msg_type = requests[0];
	route_request = false;
	route_type = RTN_MULTICAST;
	static const uint8_t multicast_families[] = {
		AF_INET, AF_INET6, RTNL_FAMILY_IPMR, RTNL_FAMILY_IP6MR,
	};
	for (size_t i = 0; i < ARRAY_SIZE(multicast_families); ++i) {
		route_family = multicast_families[i];
		TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry,
			    print_route_expiry, RTA_EXPIRES, sizeof(ticks),
			    &ticks, sizeof(ticks), printf("%" PRIu64, ticks));
	}

	route_msg_type = requests[1];
	TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry, print_route_expiry,
		    RTA_EXPIRES, sizeof(ticks), &ticks, sizeof(ticks),
		    printf("%" PRIu64, ticks));
	route_msg_type = (struct strval32) { ARG_STR(RTM_GETROUTE) };
	TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry, print_route_expiry,
		    RTA_EXPIRES, sizeof(ticks), &ticks, sizeof(ticks),
		    print_quoted_hex(&ticks, sizeof(ticks)));
	route_msg_type = requests[0];
	route_type = RTN_UNICAST;
	TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry, print_route_expiry,
		    RTA_EXPIRES, sizeof(ticks), &ticks, sizeof(ticks),
		    print_quoted_hex(&ticks, sizeof(ticks)));

	route_family = AF_INET6;
	route_type = RTN_MULTICAST;
	TEST_NLATTR_EX_(fd, nlh0, hdrlen, init_route_expiry, print_route_expiry,
			RTA_EXPIRES, "RTA_EXPIRES", 12, sizeof(ticks),
			&ticks, sizeof(ticks),
			print_quoted_hex(&ticks, sizeof(ticks)));
	TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry, print_route_expiry,
		    RTA_EXPIRES, sizeof(lifetime), &lifetime, sizeof(lifetime),
		    print_quoted_hex(&lifetime, sizeof(lifetime)));
}

static void
test_multicast_route_addrs(int fd, void *nlh0, unsigned int hdrlen)
{
	static const struct {
		unsigned int family;
		unsigned int len;
		unsigned char addr[17];
		const char *str;
	} cases[] = {
		{ .family = RTNL_FAMILY_IPMR, .len = 4,
		  .addr = { 239, 1, 2, 3 }, .str = "inet_addr(\"239.1.2.3\")" },
		{ .family = RTNL_FAMILY_IP6MR, .len = 16,
		  .addr = { 0xff, 0x02, [15] = 1 },
		  .str = "inet_pton(AF_INET6, \"ff02::1\")" },
	};

	route_msg_type = (struct strval32) { ARG_STR(RTM_NEWROUTE) };
	route_request = false;
	route_type = RTN_MULTICAST;

	for (size_t i = 0; i < ARRAY_SIZE(cases); ++i) {
		route_family = cases[i].family;
		const unsigned int len = cases[i].len;
		const unsigned char *addr = cases[i].addr;

		TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry,
			    print_route_expiry, RTA_DST, len, addr, len,
			    printf("%s", cases[i].str));
		TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry,
			    print_route_expiry, RTA_SRC, len, addr, len,
			    printf("%s", cases[i].str));
		TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry,
			    print_route_expiry, RTA_DST, len + 1, addr, len + 1,
			    print_quoted_hex(addr, len + 1));
		TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry,
			    print_route_expiry, RTA_SRC, len - 1, addr, len - 1,
			    print_quoted_hex(addr, len - 1));
		TEST_NLATTR_EX_(fd, nlh0, hdrlen, init_route_expiry,
				print_route_expiry, RTA_SRC, "RTA_SRC",
				len + 1, len, addr, len,
				print_quoted_hex(addr, len));
		TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry,
			    print_route_expiry, RTA_GATEWAY, len, addr, len,
			    print_quoted_hex(addr, len));
	}
}

static void
test_multipath_tail(int fd, void *nlh0, unsigned int hdrlen)
{
	static const char decoded[] =
		"{rtnh_len=%u, rtnh_flags=0, rtnh_hops=0, rtnh_ifindex=0}";
	static const struct rtnexthop records[] = {
		{ .rtnh_len = sizeof(struct rtnexthop) }, { .rtnh_len = 0 },
		{ .rtnh_len = sizeof(struct rtnexthop), .rtnh_hops = 7 },
	};
	const size_t short_len = sizeof(records[0]) + 1;

	/* Leave the next header readable, but outside the declared payload. */
	TEST_NLATTR_EX_(fd, nlh0, hdrlen, init_rtmsg, print_rtmsg,
			RTA_MULTIPATH, "RTA_MULTIPATH", short_len,
			short_len, records, sizeof(records),
			printf("[");
			printf(decoded, records[0].rtnh_len);
			printf(", \"\\x00\"]"));
	TEST_NLATTR(fd, nlh0, hdrlen, init_rtmsg, print_rtmsg,
		    RTA_MULTIPATH, sizeof(records), records, short_len,
		    printf("[");
		    printf(decoded, records[0].rtnh_len);
		    printf(", ... /* %p */]",
			   RTA_DATA(TEST_NLATTR_nla) + sizeof(records[0])));
	TEST_NLATTR(fd, nlh0, hdrlen, init_rtmsg, print_rtmsg,
		    RTA_MULTIPATH, sizeof(records), records, sizeof(records),
		    printf("[");
		    printf(decoded, records[0].rtnh_len);
		    printf(", [");
		    printf(decoded, records[1].rtnh_len);
		    printf(", ");
		    print_quoted_hex(&records[2], sizeof(records[2]));
		    printf("]]"));

	static const struct {
		struct rtnexthop nh;
		struct nlattr attr;
		uint32_t priority;
	} overlong = {
		.nh = { .rtnh_len = 2 * sizeof(overlong) },
		.attr = {
			.nla_len = NLA_HDRLEN + sizeof(overlong.priority),
			.nla_type = RTA_PRIORITY,
		},
		.priority = 42,
	};
	const char *overlong_data =
		(const char *) &overlong + sizeof(overlong.nh);
	TEST_NLATTR(fd, nlh0, hdrlen, init_rtmsg, print_rtmsg,
		    RTA_MULTIPATH, sizeof(overlong), &overlong,
		    sizeof(overlong),
		    printf("[");
		    printf(decoded, overlong.nh.rtnh_len);
		    printf(", ");
		    print_quoted_hex(overlong_data,
				     sizeof(overlong) - sizeof(overlong.nh));
		    printf("]"));

	static const struct {
		struct rtnexthop nh;
		struct nlattr attr;
		struct rtnexthop inner;
	} nested = {
		.nh = { .rtnh_len = sizeof(nested) },
		.attr = {
			.nla_len = NLA_HDRLEN + sizeof(nested.inner),
			.nla_type = RTA_MULTIPATH,
		},
		.inner = { .rtnh_len = sizeof(nested.inner) },
	};
	TEST_NLATTR(fd, nlh0, hdrlen, init_rtmsg, print_rtmsg,
		    RTA_MULTIPATH, sizeof(nested), &nested, sizeof(nested),
		    printf("[");
		    printf(decoded, nested.nh.rtnh_len);
		    printf(", [{nla_len=%u, nla_type=RTA_MULTIPATH}, ",
			   nested.attr.nla_len);
		    print_quoted_hex(&nested.inner, sizeof(nested.inner));
		    printf("]]"));

	static const struct {
		struct rtnexthop nh;
		struct nlattr attr;
		unsigned char addr[4];
	} mroute_nh = {
		.nh = { .rtnh_len = sizeof(mroute_nh) },
		.attr = {
			.nla_len = NLA_HDRLEN + sizeof(mroute_nh.addr),
			.nla_type = RTA_DST,
		},
		.addr = { 239, 1, 2, 3 },
	};
	route_msg_type = (struct strval32) { ARG_STR(RTM_NEWROUTE) };
	route_request = false;
	route_family = RTNL_FAMILY_IPMR;
	route_type = RTN_MULTICAST;
	TEST_NLATTR(fd, nlh0, hdrlen, init_route_expiry, print_route_expiry,
		    RTA_MULTIPATH, sizeof(mroute_nh), &mroute_nh,
		    sizeof(mroute_nh),
		    printf("[");
		    printf(decoded, mroute_nh.nh.rtnh_len);
		    printf(", [{nla_len=%u, nla_type=RTA_DST}, ",
			   mroute_nh.attr.nla_len);
		    print_quoted_hex(mroute_nh.addr, sizeof(mroute_nh.addr));
		    printf("]]"));

	struct rtnexthop many[DEFAULT_STRLEN + 1] = { 0 };
	for (size_t i = 0; i < ARRAY_SIZE(many); ++i)
		many[i].rtnh_len = sizeof(many[i]);
	void *long_msg = midtail_alloc(NLMSG_SPACE(hdrlen),
				       NLA_HDRLEN + sizeof(many));
	TEST_NLATTR(fd, long_msg, hdrlen, init_rtmsg, print_rtmsg,
		    RTA_MULTIPATH, sizeof(many), many, sizeof(many),
		    printf("[");
		    for (unsigned int i = 0; i < DEFAULT_STRLEN; ++i) {
			    printf(decoded, many[i].rtnh_len);
			    printf(", ");
		    }
		    printf("...]"));
}

int
main(void)
{
	skip_if_unavailable("/proc/self/fd/");

	const int fd = create_nl_socket(NETLINK_ROUTE);
	const unsigned int hdrlen = sizeof(struct rtmsg);
	const unsigned int nla_type = 0xffff & NLA_TYPE_MASK;
	char nla_type_str[256];
	void *nlh0 = midtail_alloc(NLMSG_SPACE(hdrlen),
				   NLA_HDRLEN + sizeof(nla_type_str));

	static char pattern[4096];
	fill_memory_ex(pattern, sizeof(pattern), 'a', 'z' - 'a' + 1);

	test_route_expiry(fd, nlh0, hdrlen);
	test_multicast_route_addrs(fd, nlh0, hdrlen);
	test_multipath_tail(fd, nlh0, hdrlen);
	static const uint16_t port = BE16(0x1234);
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen, init_rtmsg_inet, print_rtmsg_inet,
			   RTA_SPORT, pattern, port, printf("htons(4660)"));
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg_inet6, print_rtmsg_inet6,
			   RTA_DPORT, pattern, port, printf("htons(4660)"));

	sprintf(nla_type_str, "%#x /* RTA_??? */", nla_type);
	TEST_NLATTR_(fd, nlh0, hdrlen,
		     init_rtmsg, print_rtmsg,
		     nla_type, nla_type_str,
		     4, pattern, 4,
		     print_quoted_hex(pattern, 4));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_rtmsg, print_rtmsg,
		    RTA_DST, 4, pattern, 4,
		    print_quoted_hex(pattern, 4));

#define MAX_ADDR_SZ 35
	static const struct {
		uint8_t af;
		uint8_t addr[MAX_ADDR_SZ];
		const char *str;
		void (* init_fn)(struct nlmsghdr *, unsigned int);
		void (* print_fn)(unsigned int);
		uint32_t len;
	} addrs[] = {
		{ AF_UNIX,  { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 },
		  "\"\\x00\\x01\\x02\\x03\\x04\\x05\\x06\\x07\\x08\\x09\"",
		  init_rtmsg,       print_rtmsg,       10 },
		{ AF_UNIX,
		  { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, [MAX_ADDR_SZ - 1] = 0xea },
		  "\"\\x00\\x01\\x02\\x03\\x04\\x05\\x06\\x07\\x08\\x09"
		    "\\x00\\x00\\x00\\x00\\x00\\x00\\x00\\x00\\x00\\x00"
		    "\\x00\\x00\\x00\\x00\\x00\\x00\\x00\\x00\\x00\\x00"
		    "\\x00\\x00"
#if DEFAULT_STRLEN == 32
		    "\"...",
#else
		    "\\x00\\x00\\xea\"",
#endif
		  init_rtmsg,       print_rtmsg,       MAX_ADDR_SZ },
		{ AF_INET,  { 0xde, 0xca, 0xff, 0xed },
		  "inet_addr(\"222.202.255.237\")",
		  init_rtmsg_inet,  print_rtmsg_inet,  4 },
		{ AF_INET6, { 0xfa, 0xce, 0xbe, 0xef, [15] = 0xda },
		  "inet_pton(AF_INET6, \"face:beef::da\")",
		  init_rtmsg_inet6, print_rtmsg_inet6, 16 },
	};
	static const struct strval32 addr_attrs[] = {
		{ ARG_STR(RTA_DST) },
		{ ARG_STR(RTA_SRC) },
		{ ARG_STR(RTA_GATEWAY) },
		{ ARG_STR(RTA_PREFSRC) },
		{ ARG_STR(RTA_NEWDST) },
	};
	for (size_t i = 0; i < ARRAY_SIZE(addrs); i++) {
		for (size_t j = 0; j < ARRAY_SIZE(addr_attrs); j++) {
			TEST_NLATTR_(fd, nlh0, hdrlen,
				     addrs[i].init_fn, addrs[i].print_fn,
				     addr_attrs[j].val, addr_attrs[j].str,
				     addrs[i].len - 1, addrs[i].addr,
				     addrs[i].len - 1,
				     print_quoted_hex_ellipsis(addrs[i].addr,
							       addrs[i].len - 1)
				     );
			TEST_NLATTR_(fd, nlh0, hdrlen,
				     addrs[i].init_fn, addrs[i].print_fn,
				     addr_attrs[j].val, addr_attrs[j].str,
				     addrs[i].len, addrs[i].addr, addrs[i].len,
				     printf("%s", addrs[i].str));
		}
	}

	const uint32_t ifindex = ifindex_lo();
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg, print_rtmsg,
			   RTA_OIF, pattern, ifindex,
			   printf(IFINDEX_LO_STR));

	const uint32_t rt_class_id = RT_TABLE_DEFAULT;
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg, print_rtmsg,
			   RTA_TABLE, pattern, rt_class_id,
			   printf("RT_TABLE_DEFAULT"));

	struct nlattr nla = {
		.nla_type = RTAX_LOCK,
		.nla_len = sizeof(nla)
	};
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg, print_rtmsg,
			   RTA_METRICS, pattern, nla,
			   printf("{nla_len=%u, nla_type=RTAX_LOCK}",
				  nla.nla_len));
	struct rtnexthop nh = {
		.rtnh_len = sizeof(nh) - 1,
		.rtnh_flags = RTNH_F_DEAD,
		.rtnh_hops = 0xab,
		.rtnh_ifindex = ifindex_lo()
	};
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg, print_rtmsg,
			   RTA_MULTIPATH, pattern, nh,
			   printf("{rtnh_len=%u, rtnh_flags=RTNH_F_DEAD"
				  ", rtnh_hops=%u"
				  ", rtnh_ifindex=" IFINDEX_LO_STR "}",
				  nh.rtnh_len, nh.rtnh_hops));

	char buf[RTNH_ALIGN(sizeof(nh)) + sizeof(nla)];
	nh.rtnh_len = sizeof(buf);
	nla.nla_type = RTA_DST;
	memcpy(buf, &nh, sizeof(nh));
	memcpy(buf + RTNH_ALIGN(sizeof(nh)), &nla, sizeof(nla));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_rtmsg, print_rtmsg,
		    RTA_MULTIPATH, sizeof(buf), buf, sizeof(buf),
		    printf("[{rtnh_len=%u, rtnh_flags=RTNH_F_DEAD"
			   ", rtnh_hops=%u, rtnh_ifindex=" IFINDEX_LO_STR "}"
			   ", {nla_len=%u, nla_type=RTA_DST}]",
			   nh.rtnh_len, nh.rtnh_hops, nla.nla_len));

	static const struct in_addr gw_inet_addr = { .s_addr = BE32(0xdeadbeef) };
	static const uint8_t via_inet6_addr[16] = {
		0xde, 0xad, 0xfa, 0xce, 0xbe, 0xef, 0xca, 0xfe,
		0xfe, 0xed, 0xba, 0x5e, 0x00, 0x00, 0xfa, 0xde };
	static const struct rtvia rtvia = { .rtvia_family = AF_INET6 };
	char buf2[2 * (RTNH_ALIGN(sizeof(nh)) + NLMSG_ALIGN(sizeof(nla))) +
		       + NLMSG_ALIGN(sizeof(gw_inet_addr))
		       + NLMSG_ALIGN(offsetof(struct rtvia, rtvia_addr)
				     + sizeof(via_inet6_addr))];
	char *pos = buf2;

	nh.rtnh_len = RTNH_ALIGN(sizeof(nh)) + NLMSG_ALIGN(sizeof(nla))
		      + NLMSG_ALIGN(sizeof(gw_inet_addr));
	nh.rtnh_flags = 0xc0;
	nla.nla_type = RTA_GATEWAY;
	nla.nla_len = NLMSG_ALIGN(sizeof(nla))
		      + NLMSG_ALIGN(sizeof(gw_inet_addr));
	pos = mempcpy(pos, &nh, sizeof(nh));
	pos = mempcpy(pos, &nla, sizeof(nla));
	pos = mempcpy(pos, &gw_inet_addr, sizeof(gw_inet_addr));

	nh.rtnh_len = RTNH_ALIGN(sizeof(nh)) + NLMSG_ALIGN(sizeof(nla))
		      + NLMSG_ALIGN(offsetof(struct rtvia, rtvia_addr)
				    + sizeof(via_inet6_addr));
	nla.nla_type = RTA_VIA;
	nla.nla_len = NLMSG_ALIGN(sizeof(nla))
		      + NLMSG_ALIGN(offsetof(struct rtvia, rtvia_addr)
				    + sizeof(via_inet6_addr));
	pos = mempcpy(pos, &nh, sizeof(nh));
	pos = mempcpy(pos, &nla, sizeof(nla));
	pos = mempcpy(pos, &rtvia, sizeof(rtvia));
	pos = mempcpy(pos, &via_inet6_addr, sizeof(via_inet6_addr));
	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_rtmsg_inet, print_rtmsg_inet,
		    RTA_MULTIPATH, sizeof(buf2), buf2, sizeof(buf2),
		    printf("[[{rtnh_len=%u, rtnh_flags=RTNH_F_TRAP|0x80"
			   ", rtnh_hops=%u, rtnh_ifindex=" IFINDEX_LO_STR "}"
			   ", [{nla_len=%u, nla_type=RTA_GATEWAY}"
			   ", inet_addr(\"222.173.190.239\")]]"
			   ", [{rtnh_len=%u, rtnh_flags=RTNH_F_TRAP|0x80"
			   ", rtnh_hops=%u, rtnh_ifindex=" IFINDEX_LO_STR "}"
			   ", [{nla_len=%u, nla_type=RTA_VIA}"
			   ", {rtvia_family=AF_INET6"
			   ", inet_pton(AF_INET6"
			   ", \"dead:face:beef:cafe:feed:ba5e:0:fade\""
			   ", &rtvia_addr)}]]]",
			   (uint32_t) (RTNH_ALIGN(sizeof(nh))
			   + NLMSG_ALIGN(sizeof(nla))
			   + NLMSG_ALIGN(sizeof(gw_inet_addr))),
			   nh.rtnh_hops,
			   (uint32_t) (NLMSG_ALIGN(sizeof(nla))
			   + NLMSG_ALIGN(sizeof(gw_inet_addr))),
			   (uint32_t) (RTNH_ALIGN(sizeof(nh))
			   + NLMSG_ALIGN(sizeof(nla))
			   + NLMSG_ALIGN(offsetof(struct rtvia, rtvia_addr)
					 + sizeof(via_inet6_addr))),
			   nh.rtnh_hops,
			   (uint32_t) (NLMSG_ALIGN(sizeof(nla))
			   + NLMSG_ALIGN(offsetof(struct rtvia, rtvia_addr)
					 + sizeof(via_inet6_addr)))
			   ));

	static const struct rta_cacheinfo ci = {
		.rta_clntref = 0xabcdefab,
		.rta_lastuse = 0xbdadaedc,
		.rta_expires = 0xcdadebad,
		.rta_error = 0xdaedadeb,
		.rta_used = 0xedfabdad,
		.rta_id = 0xfeadbcda,
		.rta_ts = 0xacdbaded,
		.rta_tsage = 0xbadeadef
	};
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg, print_rtmsg,
			   RTA_CACHEINFO, pattern, ci,
			   printf("{");
			   PRINT_FIELD_U(ci, rta_clntref);
			   printf(", ");
			   PRINT_FIELD_U(ci, rta_lastuse);
			   printf(", ");
			   PRINT_FIELD_D(ci, rta_expires);
			   printf(", ");
			   PRINT_FIELD_U(ci, rta_error);
			   printf(", ");
			   PRINT_FIELD_U(ci, rta_used);
			   printf(", ");
			   PRINT_FIELD_X(ci, rta_id);
			   printf(", ");
			   PRINT_FIELD_U(ci, rta_ts);
			   printf(", ");
			   PRINT_FIELD_U(ci, rta_tsage);
			   printf("}"));

	static const struct rta_mfc_stats mfcs = {
		.mfcs_packets = 0xadcdedfdadefadcd,
		.mfcs_bytes = 0xbaedadedcdedadbd,
		.mfcs_wrong_if = 0xcddeabeedaedabfa
	};
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg, print_rtmsg,
			   RTA_MFC_STATS, pattern, mfcs,
			   printf("{");
			   PRINT_FIELD_U(mfcs, mfcs_packets);
			   printf(", ");
			   PRINT_FIELD_U(mfcs, mfcs_bytes);
			   printf(", ");
			   PRINT_FIELD_U(mfcs, mfcs_wrong_if);
			   printf("}"));

	static const struct rtvia via = {
		.rtvia_family = AF_INET
	};

	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg, print_rtmsg,
			   RTA_VIA, pattern, via,
			   printf("{rtvia_family=AF_INET}"));

	static const char address4[] = "12.34.56.78";
	struct in_addr a4 = {
		.s_addr = inet_addr(address4)
	};
	char rtviabuf[sizeof(via) + sizeof(a4)];
	memcpy(rtviabuf, &via, sizeof(via));
	memcpy(rtviabuf + sizeof(via), &a4, sizeof(a4));

	TEST_NLATTR(fd, nlh0, hdrlen,
		    init_rtmsg, print_rtmsg,
		    RTA_VIA, sizeof(rtviabuf), rtviabuf, sizeof(rtviabuf),
		    printf("{rtvia_family=AF_INET"
			   ", rtvia_addr=inet_addr(\"%s\")}", address4));

	const uint16_t encap_type = LWTUNNEL_ENCAP_NONE;
	TEST_NLATTR_OBJECT(fd, nlh0, hdrlen,
			   init_rtmsg, print_rtmsg,
			   RTA_ENCAP_TYPE, pattern, encap_type,
			   printf("LWTUNNEL_ENCAP_NONE"));

	/* RTA_DEL_REASON */
	static const struct strval32 del_reasons[] = {
		{ ARG_XLAT_KNOWN(0, "RT_DEL_REASON_UNSPEC") },
		{ ARG_XLAT_KNOWN(0x1, "RT_DEL_REASON_EXPIRED") },
		{ ARG_XLAT_KNOWN(0x2, "RT_DEL_REASON_RA_WITHDRAWN") },
		{ ARG_XLAT_UNKNOWN(0x3, "RT_DEL_REASON_???") },
		{ ARG_XLAT_UNKNOWN(0xdeadbeef, "RT_DEL_REASON_???") },
	};
	for (size_t i = 0; i < ARRAY_SIZE(del_reasons); i++) {
		TEST_NLATTR_OBJECT_(fd, nlh0, hdrlen, init_rtmsg, print_rtmsg,
				   RTA_DEL_REASON,
				   XLAT_KNOWN(0x20, "RTA_DEL_REASON"),
				   pattern, del_reasons[i].val,
				   printf("%s", del_reasons[i].str));
		TEST_NLATTR_(fd, nlh0, hdrlen, init_rtmsg, print_rtmsg,
			     RTA_DEL_REASON, XLAT_KNOWN(0x20, "RTA_DEL_REASON"),
			     sizeof(del_reasons[i].val) + 4,
			     &del_reasons[i].val, sizeof(del_reasons[i].val),
			     printf("%s", del_reasons[i].str));
	}

	puts("+++ exited with 0 +++");
	return 0;
}
