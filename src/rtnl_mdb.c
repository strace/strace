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
#include <netinet/in.h>
#include <linux/if_bridge.h>
#include <linux/if_ether.h>
#include <linux/rtnetlink.h>

#include "xlat/mdb_flags.h"
#include "xlat/mdb_states.h"
#include "xlat/multicast_router_types.h"
#include "xlat/rtnl_mdb_attrs.h"
#include "xlat/rtnl_mdba_get_entry_attrs.h"
#include "xlat/rtnl_mdba_mdb_attrs.h"
#include "xlat/rtnl_mdba_mdb_eattr_attrs.h"
#include "xlat/rtnl_mdba_mdb_entry_attrs.h"
#include "xlat/rtnl_mdba_router_attrs.h"
#include "xlat/rtnl_mdba_router_pattr_attrs.h"
#include "xlat/rtnl_mdba_set_entry_attrs.h"

static const nla_decoder_t mdba_mdb_eattr_nla_decoders[] = {
	[MDBA_MDB_EATTR_TIMER]	= decode_nla_clock_t,
};

static void
print_mdb_proto(uint16_t proto)
{
	proto = ntohs(proto);
	tprints_fn_begin("htons");
	if (proto)
		printxval(ethernet_protocols, proto, "ETH_P_???");
	else
		PRINT_VAL_U(proto);
	tprint_fn_end();
}

typedef typeof(((struct br_mdb_entry *) 0)->addr) mdb_addr_t;
typedef typeof(((mdb_addr_t *) 0)->u) mdb_addr_union_t;

struct br_mdb_entry_legacy {
	uint32_t ifindex;
	uint8_t state;
	mdb_addr_t addr;
};

/*
 * v4.3-rc1~96^2~365 grew the entry from 24 to 26 bytes on m68k.
 * With four-byte alignment, vid and the later flags field fit into
 * the old padding, so the layouts cannot be distinguished by length.
 */
#define HAS_LEGACY_MDB_LAYOUT \
	(sizeof(struct br_mdb_entry_legacy) < sizeof(struct br_mdb_entry))

static bool
is_legacy_mdb_entry(const unsigned int len)
{
	return HAS_LEGACY_MDB_LAYOUT
	       && len == sizeof(struct br_mdb_entry_legacy);
}

static void
print_mdb_addr_bytes(const mdb_addr_union_t *addr)
{
	tprints_object_type("bytes");
	print_quoted_string((const char *) addr, sizeof(*addr),
			    QUOTE_FORCE_HEX);
}

static void
print_mdb_mac(const mdb_addr_union_t *addr)
{
	print_mac_addr("", addr->mac_addr, sizeof(addr->mac_addr));
}

static void
print_mdb_addr(const mdb_addr_t *addr)
{
	tprint_struct_begin();
	switch (ntohs(addr->proto)) {
	case ETH_P_IP:
		print_inet_addr(AF_INET, &addr->u.ip4, sizeof(addr->u.ip4),
				"u");
		break;
	case ETH_P_IPV6:
		print_inet_addr(AF_INET6, &addr->u.ip6, sizeof(addr->u.ip6),
				"u");
		break;
	case 0:
		PRINT_FIELD_OBJ_PTR(*addr, u, print_mdb_mac);
		break;
	default:
		PRINT_FIELD_OBJ_PTR(*addr, u, print_mdb_addr_bytes);
		break;
	}
	tprint_struct_next();
	PRINT_FIELD_OBJ_VAL(*addr, proto, print_mdb_proto);
	tprint_struct_end();
}

static void
print_mdb_addr_raw(const mdb_addr_t *const addr)
{
	tprints_object_type("bytes");
	print_quoted_string((const char *) addr, sizeof(*addr),
			    QUOTE_FORCE_HEX);
}

static void
print_br_mdb_entry(const struct br_mdb_entry *const entry, const bool bulk)
{
	tprint_struct_begin();
	PRINT_FIELD_IFINDEX(*entry, ifindex);
	tprint_struct_next();
	PRINT_FIELD_XVAL(*entry, state, mdb_states, "MDB_???");

	tprint_struct_next();
	PRINT_FIELD_FLAGS(*entry, flags, mdb_flags, "MDB_FLAGS_???");
	tprint_struct_next();
	PRINT_FIELD_U(*entry, vid);

	tprint_struct_next();
	/* Bulk deletion does not accept a group address. */
	if (bulk)
		PRINT_FIELD_OBJ_PTR(*entry, addr, print_mdb_addr_raw);
	else
		PRINT_FIELD_OBJ_PTR(*entry, addr, print_mdb_addr);
	tprint_struct_end();
}

static bool
decode_legacy_mdb_entry(struct tcb *const tcp, const kernel_ulong_t addr)
{
	struct br_mdb_entry_legacy entry;

	if (!umove_or_printaddr(tcp, addr, &entry)) {
		tprint_struct_begin();
		PRINT_FIELD_IFINDEX(entry, ifindex);
		tprint_struct_next();
		PRINT_FIELD_XVAL(entry, state, mdb_states, "MDB_???");
		tprint_struct_next();
		PRINT_FIELD_OBJ_PTR(entry, addr, print_mdb_addr);
		tprint_struct_end();
	}
	return true;
}

static bool
decode_mdba_mdb_entry_info(struct tcb *const tcp,
			   const kernel_ulong_t addr,
			   const unsigned int len,
			   const void *const opaque_data)
{
	struct br_mdb_entry entry;

	if (is_legacy_mdb_entry(len))
		return decode_legacy_mdb_entry(tcp, addr);
	if (len < sizeof(entry))
		return false;
	if (umove_or_printaddr(tcp, addr, &entry))
		return true;
	print_br_mdb_entry(&entry, false);

	const size_t offset = NLMSG_ALIGN(sizeof(entry));
	if (len > offset) {
		tprint_array_element_next();
		decode_nlattr(tcp, addr + offset, len - offset,
			      rtnl_mdba_mdb_eattr_attrs, "MDBA_MDB_EATTR_???",
			      mdba_mdb_eattr_nla_decoders,
			      ARRAY_SIZE(mdba_mdb_eattr_nla_decoders), NULL);
	}

	return true;
}

static const nla_decoder_t mdba_mdb_entry_nla_decoders[] = {
	[MDBA_MDB_ENTRY_INFO]	= decode_mdba_mdb_entry_info
};

static bool
decode_mdba_mdb_entry(struct tcb *const tcp,
		      const kernel_ulong_t addr,
		      const unsigned int len,
		      const void *const opaque_data)
{
	static const unsigned int complete_types[] = { MDBA_MDB_ENTRY_INFO };
	/* Do not mistake a clipped entry for the old, shorter layout. */
	decode_nlattr_with_complete_types(
		tcp, addr, len, rtnl_mdba_mdb_entry_attrs, "MDBA_MDB_ENTRY_???",
		ARRSZ_PAIR(mdba_mdb_entry_nla_decoders), NULL, complete_types,
		HAS_LEGACY_MDB_LAYOUT ? ARRAY_SIZE(complete_types) : 0);

	return true;
}

static const nla_decoder_t mdba_mdb_nla_decoders[] = {
	[MDBA_MDB_ENTRY]	= decode_mdba_mdb_entry
};

static bool
decode_mdba_mdb(struct tcb *const tcp,
		const kernel_ulong_t addr,
		const unsigned int len,
		const void *const opaque_data)
{
	decode_nlattr(tcp, addr, len, rtnl_mdba_mdb_attrs, "MDBA_MDB_???",
		      mdba_mdb_nla_decoders,
		      ARRAY_SIZE(mdba_mdb_nla_decoders), NULL);

	return true;
}

static bool
decode_multicast_router_type(struct tcb *const tcp,
			     const kernel_ulong_t addr,
			     const unsigned int len,
			     const void *const opaque_data)
{
	uint8_t type;

	if (!umove_or_printaddr(tcp, addr, &type))
		printxval(multicast_router_types, type, "MDB_RTR_TYPE_???");

	return true;
}

static const nla_decoder_t mdba_router_pattr_nla_decoders[] = {
	[MDBA_ROUTER_PATTR_TIMER]	= decode_nla_clock_t,
	[MDBA_ROUTER_PATTR_TYPE]	= decode_multicast_router_type,
	[MDBA_ROUTER_PATTR_INET_TIMER]	= decode_nla_clock_t,
	[MDBA_ROUTER_PATTR_INET6_TIMER]	= decode_nla_clock_t,
};

static bool
decode_mdba_router_port(struct tcb *const tcp,
			const kernel_ulong_t addr,
			const unsigned int len,
			const void *const opaque_data)
{
	uint32_t ifindex;

	if (len < sizeof(ifindex))
		return false;
	else if (!umove_or_printaddr(tcp, addr, &ifindex))
		print_ifindex(ifindex);

	const size_t offset = NLMSG_ALIGN(sizeof(ifindex));
	if (len > offset) {
		tprint_array_element_next();
		decode_nlattr(tcp, addr + offset, len - offset,
			      rtnl_mdba_router_pattr_attrs,
			      "MDBA_ROUTER_PATTR_???",
			      mdba_router_pattr_nla_decoders,
			      ARRAY_SIZE(mdba_router_pattr_nla_decoders), NULL);
	}

	return true;
}

static const nla_decoder_t mdba_router_nla_decoders[] = {
	[MDBA_ROUTER_PORT]	= decode_mdba_router_port
};

static bool
decode_mdba_router(struct tcb *const tcp,
		   const kernel_ulong_t addr,
		   const unsigned int len,
		   const void *const opaque_data)
{
	decode_nlattr(tcp, addr, len, rtnl_mdba_router_attrs, "MDBA_ROUTER_???",
		      mdba_router_nla_decoders,
		      ARRAY_SIZE(mdba_router_nla_decoders), NULL);

	return true;
}

static const nla_decoder_t br_port_msg_nla_decoders[] = {
	[MDBA_MDB]	= decode_mdba_mdb,
	[MDBA_ROUTER]	= decode_mdba_router
};

static bool
decode_mdb_request_entry(struct tcb *const tcp, const kernel_ulong_t addr,
			 const unsigned int len, const void *const opaque_data)
{
	const struct nlmsghdr *const nlh = opaque_data;
	const bool bulk = nlh->nlmsg_type == RTM_DELMDB
			  && (nlh->nlmsg_flags & NLM_F_BULK);
	struct br_mdb_entry entry;

	if (nlh->nlmsg_type != RTM_GETMDB && !bulk && is_legacy_mdb_entry(len))
		return decode_legacy_mdb_entry(tcp, addr);
	if (len != sizeof(entry))
		return false;
	if (!umove_or_printaddr(tcp, addr, &entry))
		print_br_mdb_entry(&entry, bulk);
	return true;
}

static const nla_decoder_t mdb_set_nla_decoders[] = {
	[MDBA_SET_ENTRY] = decode_mdb_request_entry,
};

static const nla_decoder_t mdb_get_nla_decoders[] = {
	[MDBA_GET_ENTRY] = decode_mdb_request_entry,
};

static const unsigned int mdb_set_complete_types[] = { MDBA_SET_ENTRY };
static const unsigned int mdb_get_complete_types[] = { MDBA_GET_ENTRY };

DECL_NETLINK_ROUTE_DECODER(decode_br_port_msg)
{
	struct br_port_msg bpm = { .family = family };
	size_t offset = sizeof(bpm.family);
	bool decode_nla = false;

	tprint_struct_begin();
	PRINT_FIELD_XVAL(bpm, family, addrfams, "AF_???");
	tprint_struct_next();

	if (len >= sizeof(bpm)) {
		if (!umoven_or_printaddr(tcp, addr + offset,
					 sizeof(bpm) - offset,
					 (char *) &bpm + offset)) {
			PRINT_FIELD_IFINDEX(bpm, ifindex);
			decode_nla = true;
		}
	} else
		tprint_more_data_follows();
	tprint_struct_end();

	offset = NLMSG_ALIGN(sizeof(bpm));
	if (decode_nla && len > offset) {
		tprint_array_element_next();
		if (!(nlmsghdr->nlmsg_flags & NLM_F_REQUEST)) {
			decode_nlattr(tcp, addr + offset, len - offset,
				      rtnl_mdb_attrs, "MDBA_???",
				      ARRSZ_PAIR(br_port_msg_nla_decoders),
				      NULL);
		} else if (nlmsghdr->nlmsg_type != RTM_GETMDB) {
			decode_nlattr_with_complete_types(
				tcp, addr + offset, len - offset,
				rtnl_mdba_set_entry_attrs, "MDBA_SET_ENTRY_???",
				ARRSZ_PAIR(mdb_set_nla_decoders), nlmsghdr,
				ARRSZ_PAIR(mdb_set_complete_types));
		} else if (!(nlmsghdr->nlmsg_flags & NLM_F_DUMP)) {
			decode_nlattr_with_complete_types(
				tcp, addr + offset, len - offset,
				rtnl_mdba_get_entry_attrs, "MDBA_GET_ENTRY_???",
				ARRSZ_PAIR(mdb_get_nla_decoders), nlmsghdr,
				ARRSZ_PAIR(mdb_get_complete_types));
		} else {
			/* The dump request takes no attributes. */
			printstr_ex(tcp, addr + offset, len - offset,
				    QUOTE_FORCE_HEX);
		}
	}
}
