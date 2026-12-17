/*
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#include "netlink_generic.h"
#include "nlattr.h"

void
print_genl_header(const struct genlmsghdr *hdr, const struct xlat *cmds,
		  const char *dflt)
{
	tprint_struct_begin();
	if (cmds)
		PRINT_FIELD_XVAL(*hdr, cmd, cmds, dflt);
	else
		PRINT_FIELD_X(*hdr, cmd);
	tprint_struct_next();
	PRINT_FIELD_U(*hdr, version);
	if (hdr->reserved) {
		tprint_struct_next();
		PRINT_FIELD_X(*hdr, reserved);
	}
	tprint_struct_end();
}

typedef DECL_NETLINK_GENERIC_DECODER((*netlink_generic_decoder_t));

static struct {
	const char *family;
	const netlink_generic_decoder_t decoder;
	uint16_t id;		/* Zero if not yet resolved. */
} genl_decoders[] = {
	{ .family = "nlctrl", .decoder = decode_nlctrl, .id = GENL_ID_CTRL },
};

static bool genl_decoders_initialized;

static void
update_genl_decoders(struct tcb *const tcp)
{
	const struct xlat *xlat = genl_families_xlat(tcp);

	/*
	 * A bijective update can displace an old mapping, so re-resolve
	 * every dynamic decoder ID and clear it if its name is now absent.
	 */
	for (size_t i = 0; i < ARRAY_SIZE(genl_decoders); ++i) {
		if (genl_decoders[i].id == GENL_ID_CTRL)
			continue;
		genl_decoders[i].id =
			xrlookup(xlat, genl_decoders[i].family, 0);
	}
}

static void
initialize_genl_decoders(struct tcb *const tcp)
{
	if (genl_decoders_initialized)
		return;
	genl_decoders_initialized = true;

	update_genl_decoders(tcp);
}

void
genl_families_update(struct tcb *const tcp, const uint16_t id,
		     const char *const name, const size_t name_len)
{
	if (genl_families_xlat_update(id, name, name_len)
	    && genl_decoders_initialized)
		update_genl_decoders(tcp);
}

static netlink_generic_decoder_t
lookup_genl_decoder(struct tcb *const tcp, uint16_t id)
{
	/* The controller's fixed ID does not require registry discovery. */
	if (id != GENL_ID_CTRL)
		initialize_genl_decoders(tcp);

	for (size_t i = 0; i < ARRAY_SIZE(genl_decoders); ++i) {
		if (genl_decoders[i].id == id)
			return genl_decoders[i].decoder;
	}

	return NULL;
}

bool
decode_netlink_generic(struct tcb *const tcp,
		       const struct nlmsghdr *const nlmsghdr,
		       const kernel_ulong_t addr,
		       const unsigned int len,
		       const enum nlmsg_origin origin)
{
	struct genlmsghdr h;

	if (len < GENL_HDRLEN || nlmsghdr->nlmsg_type == NLMSG_DONE)
		return false;

	if (!umove_or_printaddr(tcp, addr, &h)) {
		netlink_generic_decoder_t decoder =
			lookup_genl_decoder(tcp, nlmsghdr->nlmsg_type);
		const bool message_complete =
			len == nlmsghdr->nlmsg_len - NLMSG_HDRLEN;
		const kernel_ulong_t attrs = addr + GENL_HDRLEN;
		const unsigned int attrs_len = len - GENL_HDRLEN;
		if (!decoder || !decoder(tcp, &h, nlmsghdr->nlmsg_flags,
					 message_complete, attrs, attrs_len,
					 origin)) {
			print_genl_header(&h, NULL, NULL);
			if (attrs_len) {
				tprint_array_element_next();
				decode_nlattr(tcp, attrs, attrs_len,
					      NULL, NULL, NULL, 0, NULL);
			}
		}
	}

	return true;
}
