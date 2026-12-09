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

#include "netlink.h"
#include <linux/rtnetlink.h>
#include <linux/if_addr.h>

#include "xlat/ifaddrflags.h"
#include "xlat/ifa_lifetimes.h"
#include "xlat/ifa_protocols.h"
#include "xlat/routing_scopes.h"
#include "xlat/rtnl_addr_attrs.h"

static bool
decode_ifa_address(struct tcb *const tcp,
		   const kernel_ulong_t addr,
		   const unsigned int len,
		   const void *const opaque_data)
{
	const struct ifaddrmsg *const ifaddr = opaque_data;

	/*
	 * There are two additional address families besides AF_INET{,6},
	 * that implement (some) address-like IFA_* attribute types,
	 * AF_PHONET (IFA_LOCAL) and AF_MCTP (IFA_ADDRESS and IFA_LOCAL),
	 * but since addresses in these address families are simple single-byte
	 * values, decode_inet_addr() is "good enough" in these cases,
	 * as it prints the addresses for unsupported address families
	 * as a hexadecimal string.
	 */
	decode_inet_addr(tcp, addr, len, ifaddr->ifa_family, NULL);

	return true;
}

static
DECL_NLA(ifa_multicast)
{
	const struct ifaddrmsg *const ifaddr = opaque_data;

	/* AF_PACKET dumps carry a link-layer address. */
	if (ifaddr->ifa_family == AF_PACKET)
		return decode_nla_hwaddr_nofamily(tcp, addr, len, opaque_data);

	return decode_ifa_address(tcp, addr, len, opaque_data);
}

static bool
decode_ifa_cacheinfo(struct tcb *const tcp,
		     const kernel_ulong_t addr,
		     const unsigned int len,
		     const void *const opaque_data)
{
	struct ifa_cacheinfo ci;

	if (len < sizeof(ci))
		return false;
	else if (!umove_or_printaddr(tcp, addr, &ci)) {
		tprint_struct_begin();
		/*
		 * ifa_lifetimes contains INFINITY_LIFE_TIME constant,
		 * that is defined in include/net/addrconf.h and is not exposed
		 * in UAPI.
		 */
		PRINT_FIELD_XVAL_U_VERBOSE(ci, ifa_prefered,
					   ifa_lifetimes, NULL);
		tprint_struct_next();
		PRINT_FIELD_XVAL_U_VERBOSE(ci, ifa_valid, ifa_lifetimes, NULL);
		tprint_struct_next();
		PRINT_FIELD_TICKS(ci, cstamp, 100, 2);
		tprint_struct_next();
		PRINT_FIELD_TICKS(ci, tstamp, 100, 2);
		tprint_struct_end();
	}

	return true;
}

static bool
decode_ifa_flags(struct tcb *const tcp,
		 const kernel_ulong_t addr,
		 const unsigned int len,
		 const void *const opaque_data)
{
	static const struct decode_nla_xlat_opts opts = {
		.xlat = ifaddrflags,
		.dflt = "IFA_F_???",
		.size = 4,
	};

	return decode_nla_flags(tcp, addr, len, &opts);
}

static bool
decode_ifa_proto(struct tcb *const tcp,
		 const kernel_ulong_t addr,
		 const unsigned int len,
		 const void *const opaque_data)
{
	static const struct decode_nla_xlat_opts opts = {
		.xlat = ifa_protocols,
		.dflt = "IFAPROT_???",
		.size = 1,
	};

	return decode_nla_xval(tcp, addr, len, &opts);
}

static const nla_decoder_t ifaddrmsg_nla_decoders[] = {
	[IFA_ADDRESS]		= decode_ifa_address,
	[IFA_LOCAL]		= decode_ifa_address,
	[IFA_LABEL]		= decode_nla_str,
	[IFA_BROADCAST]		= decode_ifa_address,
	[IFA_ANYCAST]		= decode_ifa_address,
	[IFA_CACHEINFO]		= decode_ifa_cacheinfo,
	[IFA_MULTICAST]		= decode_nla_ifa_multicast,
	[IFA_FLAGS]		= decode_ifa_flags,
	[IFA_RT_PRIORITY]	= decode_nla_u32,
	[IFA_TARGET_NETNSID]	= decode_nla_s32,
	[IFA_PROTO]		= decode_ifa_proto,
	[IFA_MC_USERS]		= decode_nla_u32,
};

DECL_NETLINK_ROUTE_DECODER(decode_ifaddrmsg)
{
	struct ifaddrmsg ifaddr = { .ifa_family = family };
	size_t offset = sizeof(ifaddr.ifa_family);
	bool decode_nla = false;

	tprint_struct_begin();
	PRINT_FIELD_XVAL(ifaddr, ifa_family, addrfams, "AF_???");
	tprint_struct_next();

	if (len >= sizeof(ifaddr)) {
		if (!umoven_or_printaddr(tcp, addr + offset,
					 sizeof(ifaddr) - offset,
					 (char *) &ifaddr + offset)) {
			PRINT_FIELD_U(ifaddr, ifa_prefixlen);
			tprint_struct_next();
			PRINT_FIELD_FLAGS(ifaddr, ifa_flags,
					  ifaddrflags, "IFA_F_???");
			tprint_struct_next();
			PRINT_FIELD_XVAL(ifaddr, ifa_scope,
					 routing_scopes, NULL);
			tprint_struct_next();
			PRINT_FIELD_IFINDEX(ifaddr, ifa_index);
			decode_nla = true;
		}
	} else
		tprint_more_data_follows();
	tprint_struct_end();

	offset = NLMSG_ALIGN(sizeof(ifaddr));
	if (decode_nla && len > offset) {
		tprint_array_element_next();
		decode_nlattr(tcp, addr + offset, len - offset,
			      rtnl_addr_attrs, "IFA_???",
			      ifaddrmsg_nla_decoders,
			      ARRAY_SIZE(ifaddrmsg_nla_decoders), &ifaddr);
	}
}
