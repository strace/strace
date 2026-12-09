/*
 * Check decoding of int 0x80 on x86_64, x32, and x86.
 *
 * Copyright (c) 2017-2021 Dmitry V. Levin <ldv@strace.io>
 * All rights reserved.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "tests.h"

#if defined __x86_64__ || defined __i386__

# include <signal.h>
# include <stdio.h>
# include <ucontext.h>
# include <unistd.h>

extern const char int_0x80_insn[];

static void
sigsegv_handler(int sig, siginfo_t *info, void *context)
{
	const ucontext_t *uc = context;
# ifdef __x86_64__
	const uintptr_t ip = uc->uc_mcontext.gregs[REG_RIP];
# else
	const uintptr_t ip = uc->uc_mcontext.gregs[REG_EIP];
# endif

	/* A disabled IA32 entry faults at the int instruction itself. */
	if (info->si_code == SI_KERNEL && ip == (uintptr_t) int_0x80_insn)
		_exit(77);

	/* SA_RESETHAND has restored the default disposition. */
	if (raise(sig))
		_exit(1);
}

int
main(void)
{
	const struct sigaction act = {
		.sa_sigaction = sigsegv_handler,
		.sa_flags = SA_SIGINFO | SA_RESETHAND
	};
	struct sigaction old_act;
	if (sigaction(SIGSEGV, &act, &old_act))
		perror_msg_and_fail("sigaction");

	/* 200 is __NR_getgid32 on x86 and __NR_tkill on x86_64. */
	__asm__ volatile("movl $200, %%eax\n\t"
			 ".globl int_0x80_insn\n\t"
			 ".hidden int_0x80_insn\n"
			 "int_0x80_insn:\n\t"
			 "int $0x80"
			 ::: "eax", "memory"
# ifdef __x86_64__
			 , "r8", "r9", "r10", "r11"
# endif
			 );

	if (sigaction(SIGSEGV, &old_act, NULL))
		perror_msg_and_fail("sigaction");

	printf("getgid32() = %d\n", getegid());

	puts("+++ exited with 0 +++");
	return 0;
}

#else

SKIP_MAIN_UNDEFINED("__x86_64__ || __i386__")

#endif
