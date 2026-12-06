#!/bin/sh -efu
#
# Check dynamic Generic Netlink family ID learning from CTRL_CMD_NEWFAMILY.
#
# Copyright (c) 2026 The strace developers.
# All rights reserved.
#
# SPDX-License-Identifier: GPL-2.0-or-later

. "${srcdir=.}/scno_tampering.sh"

run_prog ../netlink_netlink_diag

: > "$LOG" || fail_ "failed to write $LOG"
args='--inject=recvmsg,recvfrom:retval=4096'
args="$args --inject=/^recvmmsg:retval=1"
args="$args --trace=sendto,recvmsg,recvfrom,sendmmsg,recvmmsg"
[ $# -eq 0 ] || args="$* $args"
$STRACE -o "$LOG" $args "../$NAME" > "$EXP" || {
	rc=$?
	if [ $rc -eq 77 ]; then
		skip_ "$STRACE $args ../$NAME exited with code 77"
	else
		dump_log_and_fail_with \
			"$STRACE $args ../$NAME failed with code $rc"
	fi
}

match_diff "$LOG" "$EXP"

# Trace the tracer alone to detect a registry dump caused by learning.
run_prog $STRACE -qq -e trace=%network -o registry.log "$STRACE_EXE" \
	-e trace=recvmsg --inject=recvmsg:retval=4096 -o "$LOG" \
	"../$NAME" --nlctrl-only > "$EXP"
match_diff "$LOG" "$EXP"
if grep -F 'socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC)' registry.log; then
	fail_ "strace queried the Generic Netlink registry during nlctrl decoding"
fi
