/*
 * Check decoding of getsockopt and setsockopt for PACKET_FANOUT.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"

#include <stdint.h>
#include <stdio.h>
#include <sys/socket.h>

#include "xmalloc.h"

#define XLAT_MACROS_ONLY
# include "xlat/sock_packet_options.h"
# include "xlat/packet_fanout_flags.h"
# include "xlat/packet_fanout_types.h"
#undef XLAT_MACROS_ONLY

static const char *errstr;

static void
set_fanout(const void *optval, socklen_t len)
{
	int rc = setsockopt(-1, SOL_PACKET, PACKET_FANOUT, optval, len);
	errstr = sprintrc(rc);

#ifdef INJECT_RETVAL
	if (rc != INJECT_RETVAL)
		error_msg_and_fail("Return value [%d] does not match"
				   " expectations [%d]", rc, INJECT_RETVAL);

	static char inj_errstr[4096];

	snprintf(inj_errstr, sizeof(inj_errstr), "%s (INJECTED)", errstr);
	errstr = inj_errstr;
#endif
}

static int
get_fanout(void *optval, socklen_t *len)
{
	int rc = getsockopt(-1, SOL_PACKET, PACKET_FANOUT, optval, len);
	errstr = sprintrc(rc);

#ifdef INJECT_RETVAL
	if (rc != INJECT_RETVAL)
		error_msg_and_fail("Return value [%d] does not match"
				   " expectations [%d]", rc, INJECT_RETVAL);

	static char inj_errstr[4096];

	snprintf(inj_errstr, sizeof(inj_errstr), "%s (INJECTED)", errstr);
	errstr = inj_errstr;
#endif

	return rc;
}

static void
test_set(const char *pfx_str, const void *optval, unsigned int len,
	 const char *decoded)
{
	set_fanout(optval, len);
	printf("s%s, ", pfx_str);
	if (decoded)
		printf("%s", decoded);
	else
		printf("%p", optval);
	printf(", %u) = %s\n", len, errstr);
}

static void
test_get(const char *pfx_str, void *optval, socklen_t len, const char *decoded)
{
	socklen_t optlen = len;
	int rc = get_fanout(optval, &optlen);
	printf("g%s, ", pfx_str);
	if (rc >= 0 && decoded)
		printf("%s", decoded);
	else
		printf("%p", optval);
	printf(", [%u]) = %s\n", optlen, errstr);
}

static void
test_int(const char *pfx_str, uint32_t *val, const char *decoded)
{
	test_set(pfx_str, val, sizeof(*val), decoded);
	test_get(pfx_str, val, sizeof(*val), decoded);
}

int
main(void)
{
	TAIL_ALLOC_OBJECT_CONST_PTR(uint32_t, val);
	char decoded[512];
	char *pfx_str = xasprintf("etsockopt(-1, " XLAT_FMT ", " XLAT_FMT,
				  XLAT_ARGS(SOL_PACKET), XLAT_ARGS(PACKET_FANOUT));

	set_fanout(NULL, 0);
	printf("s%s, NULL, 0) = %s\n", pfx_str, errstr);

	*val = 42;
	snprintf(decoded, sizeof(decoded), "[42|" XLAT_FMT "<<16]",
		 XLAT_ARGS(PACKET_FANOUT_HASH));
	test_int(pfx_str, val, decoded);

	*val = 7 | PACKET_FANOUT_LB << 16;
	snprintf(decoded, sizeof(decoded), "[7|" XLAT_FMT "<<16]",
		 XLAT_ARGS(PACKET_FANOUT_LB));
	test_int(pfx_str, val, decoded);

	*val = 1U | ((uint32_t) PACKET_FANOUT_FLAG_DEFRAG << 16);
#if XLAT_RAW
	snprintf(decoded, sizeof(decoded), "[1|%#x<<16]", PACKET_FANOUT_FLAG_DEFRAG);
#else
	snprintf(decoded, sizeof(decoded), "[1|(" XLAT_FMT "|" XLAT_FMT ")<<16]",
		 XLAT_ARGS(PACKET_FANOUT_HASH),
		 XLAT_ARGS(PACKET_FANOUT_FLAG_DEFRAG));
#endif
	test_int(pfx_str, val, decoded);

	*val = 9 | 0x8 << 16;
	snprintf(decoded, sizeof(decoded),
		 "[9|" XLAT_UNKNOWN(0x8, "PACKET_FANOUT_???") "<<16]");
	test_int(pfx_str, val, decoded);

	/* unknown flag bit */
	*val = 3 | 0x100 << 16;
#if XLAT_RAW
	snprintf(decoded, sizeof(decoded), "[3|%#x<<16]", 0x100);
#else
	snprintf(decoded, sizeof(decoded),
		 "[3|(" XLAT_FMT "|"
		 XLAT_UNKNOWN(0x100, "PACKET_FANOUT_FLAG_???") ")<<16]",
		 XLAT_ARGS(PACKET_FANOUT_HASH));
#endif
	test_int(pfx_str, val, decoded);

	/* known flag with an unknown bit beside it */
	*val = 5U | (((uint32_t) PACKET_FANOUT_FLAG_DEFRAG | 0x100) << 16);
#if XLAT_RAW
	snprintf(decoded, sizeof(decoded), "[5|%#x<<16]",
		 PACKET_FANOUT_FLAG_DEFRAG | 0x100);
#elif XLAT_VERBOSE
	snprintf(decoded, sizeof(decoded), "[5|(" XLAT_FMT "|%#x /* %s */)<<16]",
		 XLAT_ARGS(PACKET_FANOUT_HASH),
		 PACKET_FANOUT_FLAG_DEFRAG | 0x100,
		 "PACKET_FANOUT_FLAG_DEFRAG|0x100");
#else
	snprintf(decoded, sizeof(decoded),
		 "[5|(" XLAT_FMT "|" XLAT_FMT "|%#x)<<16]",
		 XLAT_ARGS(PACKET_FANOUT_HASH),
		 XLAT_ARGS(PACKET_FANOUT_FLAG_DEFRAG), 0x100);
#endif
	test_int(pfx_str, val, decoded);

	/* Extended input: the legacy integer followed by max_num_members. */
	TAIL_ALLOC_OBJECT_CONST_ARR(uint32_t, args, 2);
	const unsigned int type_flags =
		PACKET_FANOUT_QM | PACKET_FANOUT_FLAG_ROLLOVER |
		PACKET_FANOUT_FLAG_UNIQUEID | PACKET_FANOUT_FLAG_IGNORE_OUTGOING;
	args[0] = 8 | (type_flags << 16);
	args[1] = 256;
#if XLAT_RAW
	snprintf(decoded, sizeof(decoded),
		 "{id=8, type_flags=%#x, max_num_members=256}", type_flags);
#elif XLAT_VERBOSE
	snprintf(decoded, sizeof(decoded),
		 "{id=8, type_flags=" XLAT_FMT "|%#x /* %s */"
		 ", max_num_members=256}",
		 XLAT_ARGS(PACKET_FANOUT_QM),
		 type_flags & 0xff00U,
		 "PACKET_FANOUT_FLAG_ROLLOVER|PACKET_FANOUT_FLAG_UNIQUEID|"
		 "PACKET_FANOUT_FLAG_IGNORE_OUTGOING");
#else
	snprintf(decoded, sizeof(decoded),
		 "{id=8, type_flags=" XLAT_FMT "|" XLAT_FMT "|" XLAT_FMT "|"
		 XLAT_FMT
		 ", max_num_members=256}",
		 XLAT_ARGS(PACKET_FANOUT_QM),
		 XLAT_ARGS(PACKET_FANOUT_FLAG_ROLLOVER),
		 XLAT_ARGS(PACKET_FANOUT_FLAG_UNIQUEID),
		 XLAT_ARGS(PACKET_FANOUT_FLAG_IGNORE_OUTGOING));
#endif
	test_set(pfx_str, args, 2 * sizeof(*args), decoded);
	/* An injected success cannot turn the extended input into a reply. */
	test_get(pfx_str, args, 2 * sizeof(*args), NULL);

	args[0] = args[1] = 0;
	snprintf(decoded, sizeof(decoded),
		 "{id=0, type_flags=" XLAT_FMT ", max_num_members=0}",
		 XLAT_ARGS(PACKET_FANOUT_HASH));
	test_set(pfx_str, args, 2 * sizeof(*args), decoded);

	/* Short gets and sets.  Use distinct bytes to check the exact prefix. */
	*val = 0x12345678;
	test_get(pfx_str, val, 0, NULL);
	TAIL_ALLOC_OBJECT_CONST_PTR(socklen_t, optlen);
	for (unsigned int i = 1; i < sizeof(*val); ++i) {
		test_set(pfx_str, val, i, NULL);

		*optlen = i;
		int rc = get_fanout(val, optlen);
		printf("g%s, ", pfx_str);
		if (rc < 0)
			printf("%p", val);
		else
			print_quoted_hex(val, i);
		printf(", [%u]) = %s\n", *optlen, errstr);
	}

	/* Unreadable integer and partially readable extended input. */
	test_set(pfx_str, val + 1, sizeof(*val), NULL);
	test_get(pfx_str, val + 1, sizeof(*val), NULL);
	test_set(pfx_str, val, 2 * sizeof(*val), NULL);

	puts("+++ exited with 0 +++");
	return 0;
}
