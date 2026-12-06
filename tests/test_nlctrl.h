/*
 * Helpers for injected Generic Netlink controller tests.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef STRACE_TEST_NLCTRL_H
#define STRACE_TEST_NLCTRL_H

#include "tests.h"

#include <stdint.h>
#include <sys/socket.h>
#include "netlink.h"
#include <linux/genetlink.h>

struct dyn_msg_buf {
	struct nlmsghdr nlh;
	struct genlmsghdr genl;
	char attrs[256];
};

int setup_nlctrl_socket(unsigned int *port_id);
void require_unused_family_ids(int fd, const uint16_t *ids, size_t count);

unsigned int init_nlctrl_msg(struct dyn_msg_buf *m, uint16_t flags,
			     uint32_t seq, uint32_t pid, uint8_t cmd,
			     uint8_t version);
struct nlattr *append_attr(struct dyn_msg_buf *m, unsigned int *msg_len,
			   uint16_t type, const void *data,
			   unsigned int data_len);
void append_id_attr(struct dyn_msg_buf *m, unsigned int *msg_len,
		    uint16_t type, uint16_t id);
void append_name_attr(struct dyn_msg_buf *m, unsigned int *msg_len,
		      uint16_t type, const char *name);

void inject_recvmsg_flags(int fd, struct sockaddr_nl *from, socklen_t namelen,
			  const struct iovec *iov, size_t iovlen, int msg_flags,
			  int call_flags);
void inject_recvmsg(int fd, struct sockaddr_nl *from, socklen_t namelen,
		    const struct iovec *iov, size_t iovlen);
void check_recvmsg_addr(int fd, struct sockaddr_nl *from, socklen_t namelen,
			const struct dyn_msg_buf *m, unsigned int iov_len,
			const char *flags_str, const char *cmd_str,
			const char *attrs_fmt, ...)
	ATTRIBUTE_FORMAT((printf, 8, 9));

#define check_recvmsg_one(fd, pid, ...)					\
	check_recvmsg_addr((fd),						\
			  &(struct sockaddr_nl) { .nl_family = AF_NETLINK, \
						  .nl_pid = (pid) },	\
			  sizeof(struct sockaddr_nl), __VA_ARGS__)

void check_newfamily(int fd, unsigned int port_id, unsigned int *seq,
		     uint8_t version, uint16_t id, const char *name);
void check_recvmmsg_flags_id_name(int fd, const struct dyn_msg_buf *m,
				 unsigned int iov_len, int msg_flags,
				 const char *msg_flags_str, int call_flags,
				 const char *call_flags_str, bool name_first,
				 uint16_t id, const char *name);
void check_recvfrom_flags_id_name(int fd, const struct dyn_msg_buf *m,
				 unsigned int buf_len, int call_flags,
				 const char *call_flags_str,
				 struct sockaddr_nl *from, uint16_t id,
				 const char *name);
void check_recvfrom_id_name(int fd, const struct dyn_msg_buf *m,
			   unsigned int buf_len, struct sockaddr_nl *from,
			   uint16_t id, const char *name);

void assert_family_name(int fd, void *nlh0, uint16_t id,
			const char *exp_type_str);
void assert_unknown_family(int fd, void *nlh0, uint16_t id);

#endif /* !STRACE_TEST_NLCTRL_H */
