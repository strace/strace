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
lookup_ctrl_family(const char *name, unsigned int size)
{
	for (size_t i = 0; i < ARRAY_SIZE(family_names); ++i) {
		const char *known = family_names[i].family;
		if (size == strlen(known) + 1 && !memcmp(name, known, size))
			return &family_names[i];
	}

	return NULL;
}

struct nlctrl_scan_info {
	const struct ctrl_family *family;
	uint16_t family_id;
	char family_name[GENL_NAMSIZ];
	size_t family_name_len;
	bool can_learn;
};

static void
scan_nlctrl_attrs(struct tcb *tcp, kernel_ulong_t addr, unsigned int len,
		  bool want_learn, struct nlctrl_scan_info *info)
{
	const struct ctrl_family *family = NULL;
	struct nla_scan scan = { .addr = addr, .len = len };
	struct nlattr nla;
	kernel_ulong_t payload;
	enum nla_scan_result result;

	/*
	 * Printing and learning use different rules: an unknown name can
	 * be learned without a command table, and repeated identical known
	 * names can select a table for printing but prevent learning.
	 */
	bool family_ok = true;
	bool learn_ok = want_learn;
	unsigned int id_count = 0;
	unsigned int name_count = 0;

	while ((result = next_nlattr(tcp, &scan, &nla, &payload))
	       == NLA_SCAN_ATTR) {
		const uint16_t type = nla.nla_type & NLA_TYPE_MASK;
		const uint16_t nla_flags = nla.nla_type & ~NLA_TYPE_MASK;
		const unsigned int size = nla.nla_len - NLA_HDRLEN;

		if (type == CTRL_ATTR_FAMILY_ID) {
			if (!learn_ok)
				continue;
			if (++id_count > 1 || nla_flags
			    || size != sizeof(info->family_id)
			    || umove(tcp, payload, &info->family_id)
			    || info->family_id < NLMSG_MIN_TYPE)
				learn_ok = false;
		} else if (type == CTRL_ATTR_FAMILY_NAME) {
			char name[GENL_NAMSIZ];
			const bool fetched =
				size && size <= sizeof(name)
				&& !umoven(tcp, payload, size, name);

			if (family_ok) {
				const struct ctrl_family *match =
					fetched ? lookup_ctrl_family(name, size)
						: NULL;
				if (!match || (family && family != match))
					family_ok = false;
				else
					family = match;
			}

			if (learn_ok) {
				if (++name_count > 1 || nla_flags || !fetched) {
					learn_ok = false;
				} else {
					const size_t slen = strnlen(name, size);
					if (!slen || slen + 1 != size) {
						learn_ok = false;
					} else {
						memcpy(info->family_name, name,
						       slen + 1);
						info->family_name_len = slen;
					}
				}
			}
		} else {
			continue;
		}

		if (!family_ok && !learn_ok)
			break;
	}

	/* Even a complete message can have a malformed attribute tail. */
	if (result == NLA_SCAN_END) {
		info->family = family_ok ? family : NULL;
		info->can_learn = learn_ok && id_count == 1 && name_count == 1;
	}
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

		/* A missing tail may contain a conflicting family name or ID. */
		struct nlctrl_scan_info info = { 0 };
		if (message_complete) {
			const bool may_learn =
				origin == NLMSG_ORIGIN_KERNEL
				&& !(flags & NLM_F_REQUEST)
				&& hdr->cmd == CTRL_CMD_NEWFAMILY;
			scan_nlctrl_attrs(tcp, addr, len, may_learn, &info);
		}

		tprint_array_element_next();
		decode_nlattr(tcp, addr, len, genl_ctrl_attr, "CTRL_ATTR_???",
			      ARRSZ_PAIR(decoders), info.family);

		if (info.can_learn)
			genl_families_update(tcp, info.family_id,
					     info.family_name,
					     info.family_name_len);
	}
	return true;
}
