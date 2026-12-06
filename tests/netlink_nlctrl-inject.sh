#!/bin/sh -efu
#
# Run an injected Generic Netlink controller fixture once.
#
# Copyright (c) 2026 The strace developers.
# All rights reserved.
#
# SPDX-License-Identifier: GPL-2.0-or-later

. "${srcdir=.}/scno_tampering.sh"

run_prog ../netlink_netlink_diag

: > "$LOG" || fail_ "failed to write $LOG"
args="$* ../$NAME"
$STRACE -o "$LOG" "$@" "../$NAME" > "$EXP" || {
	rc=$?
	if [ $rc -eq 77 ]; then
		skip_ "$STRACE $args exited with code 77"
	else
		dump_log_and_fail_with \
			"$STRACE $args failed with code $rc"
	fi
}

match_diff "$LOG" "$EXP"
