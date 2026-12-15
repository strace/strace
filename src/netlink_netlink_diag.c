/*
 * Copyright (c) 2016 Fabien Siron <fabien.siron@epita.fr>
 * Copyright (c) 2017 JingPiao Chen <chenjingpiao@gmail.com>
 * Copyright (c) 2017-2022 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#if SIZEOF_KERNEL_LONG_T == 4
# include "kallsyms.h"
# include "largefile_wrappers.h"
#endif
#include "netlink.h"
#include "netlink_sock_diag.h"
#include "nlattr.h"

#include <linux/sock_diag.h>
#include <linux/netlink_diag.h>

#include "xlat/netlink_diag_attrs.h"
#include "xlat/netlink_diag_show.h"
#include "xlat/netlink_socket_flags.h"
#include "xlat/netlink_states.h"

DECL_NETLINK_DIAG_DECODER(decode_netlink_diag_req)
{
	struct netlink_diag_req req = { .sdiag_family = family };
	const size_t offset = sizeof(req.sdiag_family);

	tprint_struct_begin();
	PRINT_FIELD_XVAL(req, sdiag_family, addrfams, "AF_???");
	tprint_struct_next();

	if (len >= sizeof(req)) {
		if (!umoven_or_printaddr(tcp, addr + offset,
					 sizeof(req) - offset,
					 (char *) &req + offset)) {
			if (NDIAG_PROTO_ALL == req.sdiag_protocol) {
				tprints_field_name("sdiag_protocol");
				print_xlat(NDIAG_PROTO_ALL);
			} else {
				PRINT_FIELD_XVAL(req, sdiag_protocol,
						 netlink_protocols,
						 "NETLINK_???");
			}
			tprint_struct_next();
			PRINT_FIELD_U(req, ndiag_ino);
			tprint_struct_next();
			PRINT_FIELD_FLAGS(req, ndiag_show,
					  netlink_diag_show, "NDIAG_SHOW_???");
			tprint_struct_next();
			PRINT_FIELD_COOKIE(req, ndiag_cookie);
		}
	} else
		tprint_more_data_follows();
	tprint_struct_end();
}

#if SIZEOF_KERNEL_LONG_T == 4
static unsigned int
netlink_diag_group_wordsize(void)
{
	/* A 32-bit tracer can run on a 64-bit kernel. */
	static bool probed;
	static unsigned int wordsize;
	if (!probed) {
		FILE *fp = fopen_stream("/proc/kallsyms", "r");
		wordsize = read_kallsyms_wordsize(fp);
		if (fp)
			fclose(fp);
		probed = true;
	}
	return wordsize;
}
#endif

static bool
decode_netlink_diag_groups(struct tcb *const tcp,
			   const kernel_ulong_t addr,
			   const unsigned int len,
			   const void *const opaque_data)
{
	/*
	 * Linux copies out an array of native kernel unsigned longs.
	 * Bit zero denotes multicast group 1.
	 * Even on little-endian systems, use the kernel's word size to
	 * reject fractional words and avoid decoding partially read words.
	 */
#if SIZEOF_KERNEL_LONG_T == 4
	const unsigned int wire_wordsize = netlink_diag_group_wordsize();
#else
	const unsigned int wire_wordsize = SIZEOF_KERNEL_LONG_T;
#endif
	if (!len || !wire_wordsize || len % wire_wordsize)
		return false;

	if (addr + len <= addr) {
		printaddr(addr);
		return true;
	}

	uint8_t word[sizeof(uint64_t)];
	unsigned int count = 0;
	for (unsigned int offset = 0; offset < len; offset += wire_wordsize) {
		const kernel_ulong_t word_addr = addr + offset;
		if (!tfetch_mem(tcp, word_addr, wire_wordsize, word)) {
			if (!offset) {
				printaddr(word_addr);
				return true;
			}
			if (count)
				tprint_bitset_next();
			tprint_array_element_fetch_failed(word_addr);
			break;
		}

		if (!offset)
			tprint_bitset_begin();

		int bit = -1;

		while ((bit = next_set_bit_with_wordsize(word, bit + 1,
							wire_wordsize * 8,
							wire_wordsize)) >= 0) {
			if (count)
				tprint_bitset_next();
			if (sequence_truncation_needed(tcp, ++count)) {
				tprint_more_data_follows();
				goto out;
			}
			/* Bit 0 in the bitmap is multicast group 1. */
			PRINT_VAL_U(offset * 8 + bit + 1);
		}
	}
out:
	tprint_bitset_end();

	return true;
}

static bool
decode_netlink_diag_ring(struct tcb *const tcp,
			 const kernel_ulong_t addr,
			 const unsigned int len,
			 const void *const opaque_data)
{
	struct netlink_diag_ring ndr;

	if (len < sizeof(ndr))
		return false;
	if (umove_or_printaddr(tcp, addr, &ndr))
		return true;

	tprint_struct_begin();
	PRINT_FIELD_U(ndr, ndr_block_size);
	tprint_struct_next();
	PRINT_FIELD_U(ndr, ndr_block_nr);
	tprint_struct_next();
	PRINT_FIELD_U(ndr, ndr_frame_size);
	tprint_struct_next();
	PRINT_FIELD_U(ndr, ndr_frame_nr);
	tprint_struct_end();

	return true;
}

static bool
decode_netlink_diag_flags(struct tcb *const tcp,
			  const kernel_ulong_t addr,
			  const unsigned int len,
			  const void *const opaque_data)
{
	uint32_t flags;

	if (len < sizeof(flags))
		return false;
	if (umove_or_printaddr(tcp, addr, &flags))
		return true;

	printflags(netlink_socket_flags, flags, "NDIAG_FLAG_???");

	return true;
}

static const nla_decoder_t netlink_diag_msg_nla_decoders[] = {
	[NETLINK_DIAG_MEMINFO]	= decode_nla_meminfo,
	[NETLINK_DIAG_GROUPS]	= decode_netlink_diag_groups,
	[NETLINK_DIAG_RX_RING]	= decode_netlink_diag_ring,
	[NETLINK_DIAG_TX_RING]	= decode_netlink_diag_ring,
	[NETLINK_DIAG_FLAGS]	= decode_netlink_diag_flags
};

DECL_NETLINK_DIAG_DECODER(decode_netlink_diag_msg)
{
	struct netlink_diag_msg msg = { .ndiag_family = family };
	size_t offset = sizeof(msg.ndiag_family);
	bool decode_nla = false;

	tprint_struct_begin();
	PRINT_FIELD_XVAL(msg, ndiag_family, addrfams, "AF_???");
	tprint_struct_next();

	if (len >= sizeof(msg)) {
		if (!umoven_or_printaddr(tcp, addr + offset,
					 sizeof(msg) - offset,
					 (char *) &msg + offset)) {
			PRINT_FIELD_XVAL(msg, ndiag_type,
					 socktypes, "SOCK_???");
			tprint_struct_next();
			PRINT_FIELD_XVAL(msg, ndiag_protocol,
					 netlink_protocols, "NETLINK_???");
			tprint_struct_next();
			PRINT_FIELD_XVAL(msg, ndiag_state,
					 netlink_states, "NETLINK_???");
			tprint_struct_next();
			PRINT_FIELD_U(msg, ndiag_portid);
			tprint_struct_next();
			PRINT_FIELD_U(msg, ndiag_dst_portid);
			tprint_struct_next();
			PRINT_FIELD_U(msg, ndiag_dst_group);
			tprint_struct_next();
			PRINT_FIELD_U(msg, ndiag_ino);
			tprint_struct_next();
			PRINT_FIELD_COOKIE(msg, ndiag_cookie);
			decode_nla = true;
		}
	} else
		tprint_more_data_follows();
	tprint_struct_end();

	offset = NLMSG_ALIGN(sizeof(msg));
	if (decode_nla && len > offset) {
		static const unsigned int complete_types[] = {
			NETLINK_DIAG_GROUPS,
		};

		tprint_array_element_next();
		decode_nlattr_with_complete_types(
			tcp, addr + offset, len - offset,
			netlink_diag_attrs, "NETLINK_DIAG_???",
			ARRSZ_PAIR(netlink_diag_msg_nla_decoders),
			NULL, ARRSZ_PAIR(complete_types));
	}
}
