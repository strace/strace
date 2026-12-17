/*
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#ifndef STRACE_NETLINK_GENERIC_H
# define STRACE_NETLINK_GENERIC_H

# include "netlink.h"
# include <linux/genetlink.h>

# define DECL_NETLINK_GENERIC_DECODER(genl_decode_name)	\
bool							\
genl_decode_name(struct tcb *tcp,			\
		 const struct genlmsghdr *hdr,		\
		 uint16_t flags,				\
		 bool message_complete,			\
		 kernel_ulong_t addr,			\
		 unsigned int len,			\
		 enum nlmsg_origin origin)		\
/* End of DECL_NETLINK_GENERIC_DECODER definition. */

extern DECL_NETLINK_GENERIC_DECODER(decode_nlctrl);

extern void print_genl_header(const struct genlmsghdr *,
			      const struct xlat *, const char *);
extern void genl_families_update(struct tcb *tcp, uint16_t id,
				 const char *name, size_t name_len);

#endif /* !STRACE_NETLINK_GENERIC_H */
