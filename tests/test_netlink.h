/*
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"
#include "print_fields.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include "netlink.h"

#ifdef TEST_GENL_FAMILY_ID_CHECK
# include <errno.h>
# include <unistd.h>
# include <linux/genetlink.h>

static inline bool
genl_family_id_is_unused(const int fd, const uint16_t id)
{
	const struct {
		struct nlmsghdr nlh;
		struct genlmsghdr genl;
		struct nlattr nla;
		uint16_t id;
		uint16_t pad;
	} req = {
		.nlh = {
			.nlmsg_len = sizeof(req),
			.nlmsg_type = GENL_ID_CTRL,
			.nlmsg_flags = NLM_F_REQUEST,
		},
		.genl = { .cmd = CTRL_CMD_GETFAMILY },
		.nla = {
			.nla_len = NLA_HDRLEN + sizeof(id),
			.nla_type = CTRL_ATTR_FAMILY_ID,
		},
		.id = id,
	};
	struct {
		struct nlmsghdr nlh;
		struct nlmsgerr err;
	} reply;

	/*
	 * Use read/write to keep this live query outside both the trace
	 * filter and the receive syscall injection.
	 */
	if (write(fd, &req, sizeof(req)) != sizeof(req))
		perror_msg_and_fail("query Generic Netlink family %#x", id);

	const ssize_t len = read(fd, &reply, sizeof(reply));
	if (len < 0)
		perror_msg_and_fail("read Generic Netlink reply for %#x", id);
	if (len >= (ssize_t) NLMSG_HDRLEN
	    && reply.nlh.nlmsg_type == GENL_ID_CTRL)
		return false;
	if (len >= (ssize_t) sizeof(reply) && reply.nlh.nlmsg_type == NLMSG_ERROR
	    && reply.err.error == -ENOENT)
		return true;

	error_msg_and_fail("unexpected Generic Netlink reply for %#x", id);
}
#endif

#ifndef TEST_NETLINK_MSG_FLAGS
# define TEST_NETLINK_MSG_FLAGS MSG_DONTWAIT
# define TEST_NETLINK_MSG_FLAGS_STR "MSG_DONTWAIT"
#endif

#define TEST_NETLINK_(fd_, nlh0_,					\
		      type_, type_str_,					\
		      flags_, flags_str_,				\
		      data_len_, src_, slen_, ...)			\
	do {								\
		struct nlmsghdr *const TEST_NETLINK_nlh =		\
			(nlh0_) - (slen_);				\
		const unsigned int msg_len =				\
			NLMSG_HDRLEN + (data_len_);			\
									\
		SET_STRUCT(struct nlmsghdr, TEST_NETLINK_nlh,		\
			.nlmsg_len = msg_len,				\
			.nlmsg_type = (type_),				\
			.nlmsg_flags = (flags_)				\
		);							\
		memcpy(NLMSG_DATA(TEST_NETLINK_nlh), (src_), (slen_));	\
									\
		const char *const errstr =				\
			sprintrc(sendto((fd_), TEST_NETLINK_nlh,	\
					msg_len,			\
					TEST_NETLINK_MSG_FLAGS,		\
					NULL, 0));			\
									\
		printf("sendto(%d, [{nlmsg_len=%u, nlmsg_type=%s"	\
		       ", nlmsg_flags=%s, nlmsg_seq=0, nlmsg_pid=0}, ",	\
		       (fd_), msg_len, (type_str_), (flags_str_));	\
									\
		{ __VA_ARGS__; }					\
									\
		printf("], %u, " XLAT_FMT ", NULL, 0) = %s\n",		\
		       msg_len,						\
		       XLAT_SEL(TEST_NETLINK_MSG_FLAGS,			\
				TEST_NETLINK_MSG_FLAGS_STR),		\
		       errstr);						\
	} while (0)

#define TEST_NETLINK(fd_, nlh0_, type_, flags_,				\
		     data_len_, src_, slen_, ...)			\
	TEST_NETLINK_((fd_), (nlh0_),					\
		      (type_), #type_,					\
		      (flags_), #flags_,				\
		      (data_len_), (src_), (slen_), __VA_ARGS__)

#define TEST_NETLINK_OBJECT_EX_(fd_, nlh0_,				\
				type_, type_str_,			\
				flags_, flags_str_,			\
				obj_, fallback_func, ...)		\
	do {								\
		char pattern[DEFAULT_STRLEN];				\
		fill_memory_ex(pattern, sizeof(pattern),		\
			       'a', 'z' - 'a' + 1);			\
		const unsigned int plen =				\
			sizeof(obj_) - 1 > DEFAULT_STRLEN		\
			? DEFAULT_STRLEN : (int) sizeof(obj_) - 1;	\
		/* len < sizeof(obj_) */				\
		TEST_NETLINK_((fd_), (nlh0_),				\
			      (type_), (type_str_),			\
			      (flags_), (flags_str_),			\
			      plen, pattern, plen,			\
			      (fallback_func)(pattern, plen));		\
		/* short read of sizeof(obj_) */			\
		TEST_NETLINK_((fd_), (nlh0_),				\
			      (type_), (type_str_),			\
			      (flags_), (flags_str_),			\
			      sizeof(obj_),				\
			      pattern, plen,				\
			      printf("%p",				\
				     NLMSG_DATA(TEST_NETLINK_nlh)));	\
		/* sizeof(obj_) */					\
		TEST_NETLINK_((fd_), (nlh0_),				\
			      (type_), (type_str_),			\
			      (flags_), (flags_str_),			\
			      sizeof(obj_),				\
			      &(obj_), sizeof(obj_),			\
			      __VA_ARGS__);				\
	} while (0)

#define TEST_NETLINK_OBJECT_EX(fd_, nlh0_,				\
			       type_, flags_,				\
			       obj_, fallback_func, ...)		\
	TEST_NETLINK_OBJECT_EX_((fd_), (nlh0),				\
				(type_), #type_,			\
				(flags_), #flags_,			\
				(obj_), (fallback_func), __VA_ARGS__)

#define TEST_NETLINK_OBJECT(fd_, nlh0_,					\
			    type_, flags_,				\
			    obj_, ...)					\
	TEST_NETLINK_OBJECT_EX_((fd_), (nlh0),				\
				(type_), #type_,			\
				(flags_), #flags_,			\
				(obj_), print_quoted_hex, __VA_ARGS__)
