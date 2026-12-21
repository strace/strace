/*
 * Copyright (c) 2021-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#ifndef STRACE_POKE_H
# define STRACE_POKE_H

struct poke_payload {
	union {
		char *data;		/* memory poke: data_len > 0 */
		kernel_ulong_t arg_val;	/* argument value: data_len == 0 */
	};
	uint16_t data_len;	/* "data" length, max 1024; 0 means "arg_val" */
	uint8_t arg_no;		/* number of the argument */
	uint8_t is_enter;	/* when to poke -- on entering or on exiting */
	struct list_item l;
};

uint16_t alloc_poke_data(void);
bool poke_add(uint16_t poke_idx, struct poke_payload *poke);
void poke_tcb(struct tcb *, uint16_t poke_idx, bool isenter);

#endif /* !STRACE_POKE_H */
