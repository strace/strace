/*
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#include "netlink_generic.h"
#include "nlattr.h"
#include <linux/cgroupstats.h>
#include <linux/devlink.h>
#include <linux/ethtool_netlink.h>
#include <linux/ioam6_genl.h>
#include <linux/mptcp_pm.h>
#include <linux/netdev.h>
#include <linux/nl80211.h>
#include <linux/seg6_genl.h>
#include <linux/tcp_metrics.h>
#include <linux/thermal.h>

#include "xlat/genl_ctrl_cmd.h"
#include "xlat/genl_ctrl_attr.h"
#include "xlat/genl_ctrl_attr_op.h"
#include "xlat/genl_ctrl_attr_op_flags.h"
#include "xlat/genl_ctrl_attr_mcast_grp.h"
#include "xlat/genl_ctrl_attr_policy.h"
#include "xlat/genl_devlink_cmd.h"
#include "xlat/genl_ethtool_msg_send.h"
#include "xlat/genl_ioam6_cmd.h"
#include "xlat/genl_mptcp_pm_cmd.h"
#include "xlat/genl_netdev_cmd.h"
#include "xlat/genl_nl80211_cmd.h"
#include "xlat/genl_seg6_cmd.h"
#include "xlat/genl_taskstats_cmd.h"
#include "xlat/genl_tcp_metrics_cmd.h"
#include "xlat/genl_thermal_cmd.h"

/* CTRL_ATTR_OP_ID names operations from the request command space. */
static const struct ctrl_family {
	const char *family;
	const struct xlat *cmd;
	const char *dflt;
} family_names[] = {
	{
		"nlctrl",
		genl_ctrl_cmd,
		"CTRL_CMD_???"
	}, {
		DEVLINK_GENL_NAME,
		genl_devlink_cmd,
		"DEVLINK_CMD_???"
	}, {
		ETHTOOL_GENL_NAME,
		genl_ethtool_msg_send,
		"ETHTOOL_MSG_???"
	}, {
		IOAM6_GENL_NAME,
		genl_ioam6_cmd,
		"IOAM6_CMD_???"
	}, {
		MPTCP_PM_NAME,
		genl_mptcp_pm_cmd,
		"MPTCP_PM_CMD_???"
	}, {
		NETDEV_FAMILY_NAME,
		genl_netdev_cmd,
		"NETDEV_CMD_???"
	}, {
		NL80211_GENL_NAME,
		genl_nl80211_cmd,
		"NL80211_CMD_???"
	}, {
		SEG6_GENL_NAME,
		genl_seg6_cmd,
		"SEG6_CMD_???"
	}, {
		TASKSTATS_GENL_NAME,
		genl_taskstats_cmd,
		"TASKSTATS_CMD_???"
	}, {
		TCP_METRICS_GENL_NAME,
		genl_tcp_metrics_cmd,
		"TCP_METRICS_CMD_???"
	}, {
		THERMAL_GENL_FAMILY_NAME,
		genl_thermal_cmd,
		"THERMAL_GENL_CMD_???"
	},
};

static const struct ctrl_family *
find_ctrl_family(struct tcb *tcp, kernel_ulong_t addr, unsigned int len)
{
	const struct ctrl_family *family = NULL;
	struct nla_scan scan = { .addr = addr, .len = len };
	struct nlattr nla;
	kernel_ulong_t payload;
	enum nla_scan_result result;

	while ((result = next_nlattr(tcp, &scan, &nla, &payload))
	       == NLA_SCAN_ATTR) {
		if ((nla.nla_type & NLA_TYPE_MASK) != CTRL_ATTR_FAMILY_NAME)
			continue;

		char name[GENL_NAMSIZ];
		const unsigned int size = nla.nla_len - NLA_HDRLEN;
		if (!size || size > sizeof(name)
		    || umoven(tcp, payload, size, name))
			return NULL;

		const struct ctrl_family *match = NULL;
		for (size_t i = 0; i < ARRAY_SIZE(family_names); ++i) {
			const char *known = family_names[i].family;
			if (size == strlen(known) + 1
			    && !memcmp(name, known, size)) {
				match = &family_names[i];
				break;
			}
		}
		if (!match || (family && family != match))
			return NULL;
		family = match;
	}

	return result == NLA_SCAN_END ? family : NULL;
}

static
DECL_NLA(ctrl_attr_op_id)
{
	const struct ctrl_family *family = opaque_data;
	if (len != sizeof(uint32_t))
		return false;
	if (!family)
		return decode_nla_u32(tcp, addr, len, NULL);

	struct decode_nla_xlat_opts opts = {
		.xlat = family->cmd,
		.dflt = family->dflt,
		.size = 4,
	};

	return decode_nla_xval(tcp, addr, len, &opts);
}

static
DECL_NLA(ctrl_attr_op_flags)
{
	static const struct decode_nla_xlat_opts opts = {
		.xlat = genl_ctrl_attr_op_flags,
		.dflt = "GENL_???",
		.size = 4,
	};

	return decode_nla_flags(tcp, addr, len, &opts);
}

static
DECL_NLA(ctrl_attr_op_item)
{
	static const nla_decoder_t decoders[] = {
		[CTRL_ATTR_OP_UNSPEC] = NULL,
		[CTRL_ATTR_OP_ID] = decode_nla_ctrl_attr_op_id,
		[CTRL_ATTR_OP_FLAGS] = decode_nla_ctrl_attr_op_flags,
	};

	static const unsigned int complete_types[] = { CTRL_ATTR_OP_ID };

	decode_nlattr_with_complete_types(tcp, addr, len, genl_ctrl_attr_op,
					 "CTRL_ATTR_OP_???",
					 ARRSZ_PAIR(decoders), opaque_data,
					 ARRSZ_PAIR(complete_types));
	return true;
}

static
DECL_NLA(ctrl_attr_ops)
{
	decode_nlattr_notype(tcp, addr, len, NULL, NULL,
			     decode_nla_ctrl_attr_op_item, opaque_data);
	return true;
}

static
DECL_NLA(ctrl_attr_mcast_group_item)
{
	static const nla_decoder_t decoders[] = {
		[CTRL_ATTR_MCAST_GRP_UNSPEC] = NULL,
		[CTRL_ATTR_MCAST_GRP_NAME] = decode_nla_str,
		[CTRL_ATTR_MCAST_GRP_ID] = decode_nla_x32,
	};

	decode_nlattr(tcp, addr, len,
		      genl_ctrl_attr_mcast_grp, "CTRL_ATTR_MCAST_GRP_???",
		      ARRSZ_PAIR(decoders), opaque_data);
	return true;
}

static
DECL_NLA(ctrl_attr_mcast_groups)
{
	decode_nlattr_notype(tcp, addr, len, NULL, NULL,
			     decode_nla_ctrl_attr_mcast_group_item, opaque_data);
	return true;
}

static
DECL_NLA(ctrl_attr_policy_item)
{
	decode_nlattr_notype(tcp, addr, len, NULL, NULL,
			     decode_nla_policy, opaque_data);
	return true;
}

static
DECL_NLA(ctrl_attr_policy)
{
	decode_nlattr_notype(tcp, addr, len, NULL, NULL,
			     decode_nla_ctrl_attr_policy_item, opaque_data);
	return true;
}

static
DECL_NLA(ctrl_attr_op_policy_item)
{
	static const nla_decoder_t decoders[] = {
		[CTRL_ATTR_POLICY_UNSPEC] = NULL,
		[CTRL_ATTR_POLICY_DO] = decode_nla_u32,
		[CTRL_ATTR_POLICY_DUMP] = decode_nla_u32,
	};

	decode_nlattr(tcp, addr, len,
		      genl_ctrl_attr_policy, "CTRL_ATTR_POLICY_???",
		      ARRSZ_PAIR(decoders), opaque_data);
	return true;
}

static
DECL_NLA(ctrl_attr_op_policy)
{
	decode_nlattr_notype(tcp, addr, len, NULL, NULL,
			     decode_nla_ctrl_attr_op_policy_item, opaque_data);
	return true;
}

DECL_NETLINK_GENERIC_DECODER(decode_nlctrl)
{
	print_genl_header(hdr, genl_ctrl_cmd, "CTRL_CMD_???");

	if (len > 0) {
		static const nla_decoder_t decoders[] = {
			[CTRL_ATTR_UNSPEC] = NULL,
			[CTRL_ATTR_FAMILY_ID] = decode_nla_x16,
			[CTRL_ATTR_FAMILY_NAME] = decode_nla_str,
			[CTRL_ATTR_VERSION] = decode_nla_u32,
			[CTRL_ATTR_HDRSIZE] = decode_nla_u32,
			[CTRL_ATTR_MAXATTR] = decode_nla_u32,
			[CTRL_ATTR_OPS] = decode_nla_ctrl_attr_ops,
			[CTRL_ATTR_MCAST_GROUPS] = decode_nla_ctrl_attr_mcast_groups,
			[CTRL_ATTR_POLICY] = decode_nla_ctrl_attr_policy,
			[CTRL_ATTR_OP_POLICY] = decode_nla_ctrl_attr_op_policy,
			[CTRL_ATTR_OP] = decode_nla_u32,
		};

		/* A missing tail may contain a conflicting family name. */
		const struct ctrl_family *family = message_complete
			? find_ctrl_family(tcp, addr, len) : NULL;

		tprint_array_element_next();
		decode_nlattr(tcp, addr, len, genl_ctrl_attr, "CTRL_ATTR_???",
			      ARRSZ_PAIR(decoders), family);
	}
	return true;
}
