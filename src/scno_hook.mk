# scno.h make hooks for scno.am
#
# Copyright (c) 2026 Dmitry V. Levin <ldv@strace.io>
# All rights reserved.
#
# SPDX-License-Identifier: LGPL-2.1-or-later

# Skip the hook only when all explicitly requested goals are cleanup or
# distribution goals.  An empty MAKECMDGOALS means the default build.
scno_skip_goals = clean% mostlyclean% maintainer-clean% dist%
ifneq ($(if $(MAKECMDGOALS),$(filter-out $(scno_skip_goals),$(MAKECMDGOALS)),all),)
Makefile: scno.h
endif
