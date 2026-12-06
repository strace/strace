/*
 * Exercise controller decoding without looking up a dynamic family ID.
 *
 * Copyright (c) 2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "test_nlctrl.h"

#include <stdio.h>

int
main(void)
{
	unsigned int port_id;
	unsigned int seq = 0;
	const int fd = setup_nlctrl_socket(&port_id);

	check_newfamily(fd, port_id, &seq, 2, 0x3e0, "dyn_early");
	puts("+++ exited with 0 +++");
	return 0;
}
