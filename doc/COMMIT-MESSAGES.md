# Commit Message Guide

Use ChangeLog-style messages so release tooling can generate the ChangeLog.
Run `git diff --check` before committing.

## Basic Structure

```text
component: describe the change in the imperative

State the purpose and approach if the summary and entries don't make
both clear. Explain why, rather than walking through the diff.

* path/to/file.c (function_name): Describe the change.
(another_function): Describe another change in the same file.
* path/to/file.h: Describe the file-level change.

Trailer-Name: value
```

### Title (Summary Line)

Use an imperative summary under 72 characters. Use a component prefix
when it helps identify the change (`xlat:`, `tests:`, `doc:`), or start
with the action, as in `Implement fchroot syscall decoding`.

### Body Format

Leave the second line blank. Omit the explanatory paragraph if the
summary and ChangeLog entries are enough. Put non-trivial implementation
details in comments near the relevant code. Aim to wrap the body at 72
characters; don't break URLs, paths, or code excerpts just to fit.

### ChangeLog-Style Entries

- Include every changed file, using paths relative to the repository root.
- Start each file with `* path:`, or `* path (symbol):` for a specific
  function, macro, or constant. Put additional symbols for the same file
  on continuation lines, as shown above.
- Start descriptions with a capitalized imperative verb and end them
  with a period. Use “Likewise.” only if the same change applies.
- Follow [the NEWS guidelines](#what-belongs-in-news) and list `NEWS`
  in the commit message when the commit changes it.

## What Belongs in NEWS

Add a [`NEWS`](../NEWS) entry for each noteworthy change that users,
builders, or packagers will notice in the release. Describe the outcome
and when it applies. Do not include implementation details in `NEWS`.
Leave `NEWS` unchanged if no change meets this standard.

## Reviewing NEWS

Before submitting, compare the full series diff with its `NEWS` diff,
even if the latter is empty. Add missing entries, remove internal
details, combine overlapping entries, and verify claims against the
base. Where practical, use regression tests to compare the relevant
behavior on the base and the series tip. Follow the wording and
grouping of nearby entries. Fold corrections into the relevant commits.

From the repository root:

```sh
git diff origin/master...HEAD
git diff origin/master...HEAD -- NEWS
```

Use the actual target branch instead of `origin/master` if it differs.

## Common Patterns

For kernel-driven changes, identify the introducing or motivating kernel
commit. In the Linux tree, use `git describe --match='v*' --contains
COMMIT` to get the repository's preferred reference form. Use the same
command in the strace tree for strace commit references.

For generated files, name the generator. For imported headers, say which
Linux release or release candidate was used and that the headers came
from `headers_install`. For a revert, keep Git's `This reverts commit
<full-hash>.` line and explain why the change is being reverted.

## Examples

An xlat update whose purpose is clear from its entries:

```text
xlat: update BR_* constants

* src/xlat/rtnl_ifla_br_boolopts.in (BR_BOOLOPT_FDB_LOCAL_VLAN_0):
New constant introduced by Linux kernel commit v6.18-rc1~132^2~195^2~4.
* src/xlat/rtnl_ifla_br_boolopt_flags.in
(1<<BR_BOOLOPT_FDB_LOCAL_VLAN_0): Likewise.
* tests/nlattr_ifla_linkinfo.c (main): Update expected output.
* NEWS: Mention this change.
```

A fix that needs a short explanation:

```text
xlat: move SO_DEVMEM_DONTNEED to the socket-option table

Unlike SCM_DEVMEM_LINEAR and SCM_DEVMEM_DMABUF, SO_DEVMEM_DONTNEED
is a setsockopt option, not a control message type.

* src/xlat/scmvals.in (SO_DEVMEM_DONTNEED): Remove.
* src/xlat/setsock_options.in (SO_DEVMEM_DONTNEED): Add.
```

A new decoder with source, build, and test registration:

```text
Implement decoding of fchroot syscall

The syscall was introduced by Linux kernel commit v7.3-rc1~236^2^2~4
and wired up for all architectures by v7.3-rc1~236^2^2~2.

* src/fchroot.c: New file.
* src/Makefile.am (libstrace_a_SOURCES): Add fchroot.c.
* src/linux/generic/syscallent-common.h [BASE_NR + 472]: Wire up
fchroot.
* tests/fchroot.c: New file.
* tests/fchroot-y.c: Likewise.
* tests/gen_tests.in (fchroot, fchroot-y): New tests.
* tests/pure_executables.list: Add fchroot and fchroot-y.
* tests/.gitignore: Likewise.
* NEWS: Mention this change.
```

## Commit Trailers

Place trailers after the ChangeLog entries, separated by a blank line.
Use the spellings below, one trailer per line; repeat a trailer on
separate lines if needed.

In a new commit, prefer to put human attribution before references.
When amending a commit, you may append new attribution trailers,
including `Co-authored-by` and `Assisted-by`, after existing trailers.
Do not reorder trailers solely to satisfy the preferred order.

When an agent contributes to a new or amended commit, it appends its own
`Assisted-by` trailer unless an identical one is already present. Keep
existing `Assisted-by` trailers. `Assisted-by` need not be the last trailer.

| Trailer | Value and use |
|---|---|
| `Co-authored-by` | `Name <email>`; another human co-author. |
| `Signed-off-by` | `Name <email>`; DCO certification, typically for external contributions. |
| `Suggested-by`, `Reported-by`, `Reviewed-by`, `Originally-by` | `Name <email>`; credit the suggestion, report, review, or original work. |
| `Fixes` | `<commit-spec> "commit title"` or an issue URL; identifies a bug being fixed. |
| `Resolves`, `Closes` | Issue URL; indicates that the issue is resolved or can be closed. |
| `References` | Issue or discussion URL; related but not necessarily resolved. |
| `Complements` | `<commit-spec> "commit title"`; related work this change builds on. |
| `Assisted-by` | `AGENT_NAME:MODEL_VERSION`; required only for AI-assisted commits. Use the actual agent and model version. |
