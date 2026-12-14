/*
 * Copyright (c) 2018 Chen Jingpiao <chenjingpiao@gmail.com>
 * Copyright (c) 2018-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#include "nlattr.h"

#include <netinet/in.h>
#include <arpa/inet.h>
#include "netlink.h"
#include <linux/netfilter/nfnetlink.h>

#include "xlat/netfilter_versions.h"
#include "xlat/nl_netfilter_batch_attrs.h"
#include "xlat/nl_netfilter_msg_types.h"
#include "xlat/nl_netfilter_subsys_ids.h"

static const nla_decoder_t nfnl_batch_decoders[] = {
	[NFNL_BATCH_GENID] = decode_nla_be32,
};

static void
print_nfgenmsg_res_id(const uint16_t raw, const uint16_t type)
{
	uint16_t id = ntohs(raw);

	if (type == NFNL_MSG_BATCH_BEGIN) {
		/*
		 * nfnetlink_rcv_skb_batch accepts the old nft host-order
		 * encoding.  Ordinary nftables messages can carry a
		 * generation sequence instead; BATCH_END ignores res_id.
		 */
		const bool legacy = raw == NFNL_SUBSYS_NFTABLES && id != raw;
		if (legacy)
			id = NFNL_SUBSYS_NFTABLES;

		const char *const name = xlookup(nl_netfilter_subsys_ids, id);
		if (name) {
			if (legacy) {
				print_xlat_ex(raw, name, XLAT_STYLE_DEFAULT);
				return;
			}

			const int style = xlat_verbose(xlat_verbosity);
			if (style != XLAT_STYLE_ABBREV)
				PRINT_VAL_X(raw);
			if (style == XLAT_STYLE_RAW)
				return;

			if (style == XLAT_STYLE_VERBOSE)
				tprint_comment_begin();
			tprints_fn_begin("htons");
			tprints_xlat_const(name);
			tprint_fn_end();
			if (style == XLAT_STYLE_VERBOSE)
				tprint_comment_end();
			return;
		}
	}

	tprints_fn_begin("htons");
	PRINT_VAL_U(id);
	tprint_fn_end();
}

bool
decode_netlink_netfilter(struct tcb *const tcp,
			 const struct nlmsghdr *const nlmsghdr,
			 const kernel_ulong_t addr,
			 const unsigned int len,
			 const enum nlmsg_origin origin)
{
	if (nlmsghdr->nlmsg_type == NLMSG_DONE)
		return false;

	struct nfgenmsg nfmsg;

	if (len < sizeof(nfmsg))
		printstr_ex(tcp, addr, len, QUOTE_FORCE_HEX);
	else if (!umove_or_printaddr(tcp, addr, &nfmsg)) {
		tprint_struct_begin();
		PRINT_FIELD_XVAL(nfmsg, nfgen_family, addrfams, "AF_???");
		tprint_struct_next();
		PRINT_FIELD_XVAL(nfmsg, version, netfilter_versions,
				 "NFNETLINK_???");

		tprint_struct_next();
		PRINT_FIELD_OBJ_VAL(nfmsg, res_id, print_nfgenmsg_res_id,
				    nlmsghdr->nlmsg_type);
		tprint_struct_end();

		const size_t offset = NLMSG_ALIGN(sizeof(nfmsg));
		if (len > offset) {
			tprint_array_element_next();
			if (nlmsghdr->nlmsg_type == NFNL_MSG_BATCH_BEGIN) {
				decode_nlattr(tcp, addr + offset, len - offset,
					      nl_netfilter_batch_attrs,
					      "NFNL_BATCH_???",
					      ARRSZ_PAIR(nfnl_batch_decoders),
					      NULL);
			} else if (nlmsghdr->nlmsg_type == NFNL_MSG_BATCH_END
				   || nlmsghdr->nlmsg_type < NLMSG_MIN_TYPE) {
				printstr_ex(tcp, addr + offset,
					    len - offset, QUOTE_FORCE_HEX);
			} else {
				decode_nlattr(tcp, addr + offset, len - offset,
					      NULL, NULL, NULL, 0, NULL);
			}
		}
	}

	return true;
}
