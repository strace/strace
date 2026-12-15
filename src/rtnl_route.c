/*
 * Copyright (c) 2016 Fabien Siron <fabien.siron@epita.fr>
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2016-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#include "netlink_route.h"
#include "nlattr.h"

#include <netinet/in.h>
#include <sys/socket.h>
#include <linux/ip.h>
#include <linux/rtnetlink.h>

#include "xlat/ip_type_of_services.h"
#include "xlat/lwtunnel_encap_types.h"
#include "xlat/route_nexthop_flags.h"
#include "xlat/routing_flags.h"
#include "xlat/routing_protocols.h"
#include "xlat/routing_table_ids.h"
#include "xlat/routing_types.h"
#include "xlat/rt_del_reason.h"
#include "xlat/rtnl_route_attrs.h"
#include "xlat/rtnl_family.h"
#include "xlat/rtnl_rta_metrics_attrs.h"

DECL_NLA(rt_class)
{
	uint32_t num;

	if (len < sizeof(num))
		return false;
	if (!umove_or_printaddr(tcp, addr, &num))
		printxval(routing_table_ids, num, NULL);
	return true;
}

DECL_NLA(rt_proto)
{
	uint8_t num;

	if (len < sizeof(num))
		return false;
	if (!umove_or_printaddr(tcp, addr, &num))
		printxval(routing_protocols, num, "RTPROT_???");
	return true;
}

struct route_attr_ctx {
	const struct nlmsghdr *nlh;
	uint8_t family;
	uint8_t type;
	bool in_nexthop;
};

static bool
decode_route_addr(struct tcb *const tcp,
		  const kernel_ulong_t addr,
		  const unsigned int len,
		  const void *const opaque_data)
{
	const struct route_attr_ctx *const ctx = opaque_data;

	decode_inet_addr(tcp, addr, len, ctx->family, NULL);

	return true;
}

static
DECL_NLA(route_prefix)
{
	const struct route_attr_ctx *const ctx = opaque_data;

	/* The multicast routing families use IP addresses for RTA_DST/SRC. */
	if (!ctx->in_nexthop && ctx->family == RTNL_FAMILY_IPMR)
		return len == sizeof(struct in_addr)
		       && decode_nla_in_addr(tcp, addr, len, NULL);
	if (!ctx->in_nexthop && ctx->family == RTNL_FAMILY_IP6MR)
		return len == sizeof(struct in6_addr)
		       && decode_nla_in6_addr(tcp, addr, len, NULL);

	return decode_route_addr(tcp, addr, len, ctx);
}

static const nla_decoder_t rta_metrics_nla_decoders[] = {
	[RTAX_LOCK]		= decode_nla_u32,
	[RTAX_MTU]		= decode_nla_u32,
	[RTAX_WINDOW]		= decode_nla_u32,
	[RTAX_RTT]		= decode_nla_u32,
	[RTAX_RTTVAR]		= decode_nla_u32,
	[RTAX_SSTHRESH]		= decode_nla_u32,
	[RTAX_CWND]		= decode_nla_u32,
	[RTAX_ADVMSS]		= decode_nla_u32,
	[RTAX_REORDERING]	= decode_nla_u32,
	[RTAX_HOPLIMIT]		= decode_nla_u32,
	[RTAX_INITCWND]		= decode_nla_u32,
	[RTAX_FEATURES]		= decode_nla_u32,
	[RTAX_RTO_MIN]		= decode_nla_u32,
	[RTAX_INITRWND]		= decode_nla_u32,
	[RTAX_QUICKACK]		= decode_nla_u32,
	[RTAX_CC_ALGO]		= decode_nla_str
};

static bool
decode_rta_metrics(struct tcb *const tcp,
		   const kernel_ulong_t addr,
		   const unsigned int len,
		   const void *const opaque_data)
{
	decode_nlattr(tcp, addr, len, rtnl_rta_metrics_attrs,
		      "RTAX_???", rta_metrics_nla_decoders,
		      ARRAY_SIZE(rta_metrics_nla_decoders), opaque_data);

	return true;
}

static bool
decode_rta_multipath(struct tcb *const tcp,
		     const kernel_ulong_t addr,
		     const unsigned int len,
		     const void *const opaque_data);

static bool
decode_rta_cacheinfo(struct tcb *const tcp,
		     const kernel_ulong_t addr,
		     const unsigned int len,
		     const void *const opaque_data)
{
	struct rta_cacheinfo ci;

	if (len < sizeof(ci))
		return false;
	else if (!umove_or_printaddr(tcp, addr, &ci)) {
		tprint_struct_begin();
		PRINT_FIELD_U(ci, rta_clntref);
		tprint_struct_next();
		PRINT_FIELD_U(ci, rta_lastuse);
		tprint_struct_next();
		PRINT_FIELD_D(ci, rta_expires);
		tprint_struct_next();
		PRINT_FIELD_U(ci, rta_error);
		tprint_struct_next();
		PRINT_FIELD_U(ci, rta_used);
		tprint_struct_next();
		PRINT_FIELD_X(ci, rta_id);
		tprint_struct_next();
		PRINT_FIELD_U(ci, rta_ts);
		tprint_struct_next();
		PRINT_FIELD_U(ci, rta_tsage);
		tprint_struct_end();
	}

	return true;
}

static bool
decode_rta_mfc_stats(struct tcb *const tcp,
		     const kernel_ulong_t addr,
		     const unsigned int len,
		     const void *const opaque_data)
{
	struct rta_mfc_stats mfcs;

	if (len < sizeof(mfcs))
		return false;
	else if (!umove_or_printaddr(tcp, addr, &mfcs)) {
		tprint_struct_begin();
		PRINT_FIELD_U(mfcs, mfcs_packets);
		tprint_struct_next();
		PRINT_FIELD_U(mfcs, mfcs_bytes);
		tprint_struct_next();
		PRINT_FIELD_U(mfcs, mfcs_wrong_if);
		tprint_struct_end();
	}

	return true;
}

static bool
decode_rtvia(struct tcb *const tcp,
	     const kernel_ulong_t addr,
	     const unsigned int len,
	     const void *const opaque_data)
{
	struct rtvia via;

	if (len < sizeof(via))
		return false;
	else if (!umove_or_printaddr(tcp, addr, &via)) {
		tprint_struct_begin();
		PRINT_FIELD_XVAL(via, rtvia_family, addrfams, "AF_???");

		const unsigned int offset = offsetof(struct rtvia, rtvia_addr);

		if (len > offset) {
			tprint_struct_next();
			decode_inet_addr(tcp, addr + offset, len - offset,
					 via.rtvia_family, "rtvia_addr");
		}
		tprint_struct_end();
	}

	return true;
}

DECL_NLA(lwt_encap_type)
{
	uint16_t type;

	if (len < sizeof(type))
		return false;
	else if (!umove_or_printaddr(tcp, addr, &type))
		printxval(lwtunnel_encap_types, type, "LWTUNNEL_ENCAP_???");

	return true;
}

static bool
decode_rta_del_reason(struct tcb *const tcp,
		      const kernel_ulong_t addr,
		      const unsigned int len,
		      const void *const opaque_data)
{
	static const struct decode_nla_xlat_opts opts = {
		.xlat = rt_del_reason,
		.dflt = "RT_DEL_REASON_???",
		.size = 4,
	};

	return decode_nla_xval(tcp, addr, len, &opts);
}

static
DECL_NLA(rta_expires)
{
	const struct route_attr_ctx *const ctx = opaque_data;
	/* Neither expiry format is defined for a nexthop attribute. */
	if (ctx->in_nexthop)
		return false;

	const bool request = ctx->nlh->nlmsg_flags & NLM_F_REQUEST;

	/* IPv6 route adds and deletes both use rtm_to_fib6_config(). */
	if (request && (ctx->nlh->nlmsg_type == RTM_NEWROUTE
			|| ctx->nlh->nlmsg_type == RTM_DELROUTE)
	    && ctx->family == AF_INET6 && len == sizeof(uint32_t))
		return decode_nla_u32(tcp, addr, len, NULL);

	/*
	 * IPv4 and IPv6 multicast route lookups can append RTA_EXPIRES
	 * via mr_fill_mroute() without changing the address family.
	 */
	const bool mroute = (ctx->family == RTNL_FAMILY_IPMR
			     || ctx->family == RTNL_FAMILY_IP6MR)
			    && (ctx->nlh->nlmsg_type == RTM_NEWROUTE
				|| ctx->nlh->nlmsg_type == RTM_DELROUTE);
	const bool lookup = (ctx->family == AF_INET || ctx->family == AF_INET6)
			    && ctx->nlh->nlmsg_type == RTM_NEWROUTE;
	if (!request && ctx->type == RTN_MULTICAST && len == sizeof(uint64_t)
	    && (mroute || lookup))
		return decode_nla_u64(tcp, addr, len, NULL);

	return false;
}

static const nla_decoder_t rtmsg_nla_decoders[] = {
	[RTA_DST]		= decode_nla_route_prefix,
	[RTA_SRC]		= decode_nla_route_prefix,
	[RTA_IIF]		= decode_nla_ifindex,
	[RTA_OIF]		= decode_nla_ifindex,
	[RTA_GATEWAY]		= decode_route_addr,
	[RTA_PRIORITY]		= decode_nla_u32,
	[RTA_PREFSRC]		= decode_route_addr,
	[RTA_METRICS]		= decode_rta_metrics,
	[RTA_MULTIPATH]		= decode_rta_multipath,
	[RTA_PROTOINFO]		= decode_nla_u32,
	[RTA_FLOW]		= decode_nla_u32,
	[RTA_CACHEINFO]		= decode_rta_cacheinfo,
	[RTA_SESSION]		= NULL, /* unused */
	[RTA_MP_ALGO]		= decode_nla_u32,
	[RTA_TABLE]		= decode_nla_rt_class,
	[RTA_MARK]		= decode_nla_u32,
	[RTA_MFC_STATS]		= decode_rta_mfc_stats,
	[RTA_VIA]		= decode_rtvia,
	[RTA_NEWDST]		= decode_route_addr,
	[RTA_PREF]		= decode_nla_u8,
	[RTA_ENCAP_TYPE]	= decode_nla_lwt_encap_type,
	[RTA_ENCAP]		= NULL, /* unimplemented */
	[RTA_EXPIRES]		= decode_nla_rta_expires,
	[RTA_PAD]		= NULL,
	[RTA_UID]		= decode_nla_u32,
	[RTA_TTL_PROPAGATE]	= decode_nla_u8,
	[RTA_IP_PROTO]		= decode_nla_u8,
	[RTA_SPORT]		= decode_nla_be16,
	[RTA_DPORT]		= decode_nla_be16,
	[RTA_NH_ID]		= decode_nla_u32,
	[RTA_FLOWLABEL]		= decode_nla_be32,
	[RTA_DEL_REASON]	= decode_rta_del_reason,
};

static void
decode_route_attrs(struct tcb *const tcp, const kernel_ulong_t addr,
		   const unsigned int len,
		   const struct route_attr_ctx *const ctx)
{
	static const unsigned int complete_types[] = { RTA_EXPIRES };
	static const unsigned int complete_mroute_types[] = {
		RTA_EXPIRES, RTA_DST, RTA_SRC,
	};
	const bool mroute = ctx->family == RTNL_FAMILY_IPMR
			    || ctx->family == RTNL_FAMILY_IP6MR;

	decode_nlattr_with_complete_types(
		tcp, addr, len, rtnl_route_attrs, "RTA_???",
		ARRSZ_PAIR(rtmsg_nla_decoders), ctx,
		mroute ? complete_mroute_types : complete_types,
		mroute ? ARRAY_SIZE(complete_mroute_types)
		       : ARRAY_SIZE(complete_types));
}

/*
 * RTA_MULTIPATH payload is a list of struct rtnexthop-headed RTA_* netlink
 * attributes:
 *
 * {RTA_MULTIPATH nlattr hdr} [ [{struct rtnexthop}, {RTA_* nlattr}],
 *                              [{struct rtnexthop}, {RTA_* nlattr}], ... ]
 */
static bool
decode_rta_multipath(struct tcb *const tcp,
		     const kernel_ulong_t addr,
		     const unsigned int len,
		     const void *const opaque_data)
{
	bool is_array = false;
	struct rtnexthop nh;
	kernel_ulong_t cur = addr;
	unsigned int left = len;
	const struct route_attr_ctx *const ctx = opaque_data;

	/* RTA_MULTIPATH is a route attribute, not a nexthop attribute. */
	if (ctx->in_nexthop || len < sizeof(nh))
		return false;

	struct route_attr_ctx nh_ctx = *ctx;

	nh_ctx.in_nexthop = true;

	for (unsigned int elt = 0; ; ++elt) {
		if (elt) {
			tprint_array_next();
			if (sequence_truncation_needed(tcp, elt + 1)) {
				tprint_more_data_follows();
				break;
			}
		}

		if (left < sizeof(nh)) {
			tprint_object_begin();
			printstr_ex(tcp, cur, left, QUOTE_FORCE_HEX);
			tprint_object_end();
			break;
		}
		if (!tfetch_obj(tcp, cur, &nh)) {
			if (is_array)
				tprint_array_element_fetch_failed(cur);
			else
				printaddr(cur);
			break;
		}

		const bool valid = nh.rtnh_len >= sizeof(nh)
				   && nh.rtnh_len <= left;
		const unsigned int step = RTNH_ALIGN(nh.rtnh_len);
		const bool next = valid && step < left && cur + step > cur;
		const unsigned int offset = RTNH_ALIGN(sizeof(nh));
		/* Preserve the rest as raw bytes if the length is invalid. */
		const unsigned int record_len = valid ? nh.rtnh_len : left;
		const bool has_data = record_len > offset;

		if (!elt && next) {
			tprint_array_begin();
			is_array = true;
		}

		if (is_array)
			tprint_object_begin();

		if (has_data) {
			tprint_array_begin();
			tprint_object_begin();
		}

		/* print the whole structure regardless of its rtnh_len */
		tprint_struct_begin();
		PRINT_FIELD_U(nh, rtnh_len);
		tprint_struct_next();
		PRINT_FIELD_FLAGS(nh, rtnh_flags,
				  route_nexthop_flags, "RTNH_F_???");
		tprint_struct_next();
		PRINT_FIELD_U(nh, rtnh_hops);
		tprint_struct_next();
		PRINT_FIELD_IFINDEX(nh, rtnh_ifindex);
		tprint_struct_end();

		if (has_data) {
			tprint_array_element_next();
			if (valid)
				decode_route_attrs(tcp, cur + offset,
						   record_len - offset,
						   &nh_ctx);
			else
				printstr_ex(tcp, cur + offset,
					    record_len - offset,
					    QUOTE_FORCE_HEX);
			tprint_object_end();
			tprint_array_end();
		}

		if (is_array)
			tprint_object_end();

		if (!next)
			break;

		cur += step;
		left -= step;
	}

	if (is_array)
		tprint_array_end();

	return true;
}

DECL_NETLINK_ROUTE_DECODER(decode_rtmsg)
{
	struct rtmsg rtmsg = { .rtm_family = family };
	size_t offset = sizeof(rtmsg.rtm_family);
	bool decode_nla = false;

	tprint_struct_begin();
	PRINT_FIELD_XVALS(rtmsg, rtm_family, "AF_???", rtnl_family, addrfams);
	tprint_struct_next();

	if (len >= sizeof(rtmsg)) {
		if (!umoven_or_printaddr(tcp, addr + offset,
					 sizeof(rtmsg) - offset,
					 (char *) &rtmsg + offset)) {
			PRINT_FIELD_U(rtmsg, rtm_dst_len);
			tprint_struct_next();
			PRINT_FIELD_U(rtmsg, rtm_src_len);
			tprint_struct_next();
			PRINT_FIELD_FLAGS(rtmsg, rtm_tos,
					  ip_type_of_services, "IPTOS_???");
			tprint_struct_next();
			PRINT_FIELD_XVAL(rtmsg, rtm_table,
					 routing_table_ids, NULL);
			tprint_struct_next();
			PRINT_FIELD_XVAL(rtmsg, rtm_protocol,
					 routing_protocols, "RTPROT_???");
			tprint_struct_next();
			PRINT_FIELD_XVAL(rtmsg, rtm_scope,
					 routing_scopes, NULL);
			tprint_struct_next();
			PRINT_FIELD_XVAL(rtmsg, rtm_type,
					 routing_types, "RTN_???");
			tprint_struct_next();
			PRINT_FIELD_FLAGS(rtmsg, rtm_flags,
					  routing_flags, "RTM_F_???");
			decode_nla = true;
		}
	} else
		tprint_more_data_follows();
	tprint_struct_end();

	offset = NLMSG_ALIGN(sizeof(rtmsg));
	if (decode_nla && len > offset) {
		const struct route_attr_ctx ctx = {
			.nlh = nlmsghdr,
			.family = rtmsg.rtm_family,
			.type = rtmsg.rtm_type,
		};
		tprint_array_element_next();
		decode_route_attrs(tcp, addr + offset, len - offset, &ctx);
	}
}
