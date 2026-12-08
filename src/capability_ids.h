/* SPDX-License-Identifier: LGPL-2.1-or-later */

#ifndef STRACE_CAPABILITY_IDS_H
# define STRACE_CAPABILITY_IDS_H

/* Capability numbers from the Linux UAPI. */
enum {
# include "caps0.h"
# include "caps1.h"
};

#endif /* !STRACE_CAPABILITY_IDS_H */
