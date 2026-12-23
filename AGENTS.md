# AGENTS.md

Preserve compatibility across Linux kernel versions and supported ABIs.
See [the developer documentation index](doc/README.md) for other tasks.

## Before Editing

- In C code, use tabs for indentation, `/* */` comments, designated
  structure initializers, and an 80-column limit. See
  [CONTRIBUTING.md](CONTRIBUTING.md) for the full style guide.
- Before adding or changing a decoder, read the relevant guide:
  [syscall](doc/HOWTO_ADD_SYSCALL.md), [ioctl](doc/HOWTO_ADD_IOCTL.md),
  or [netlink](doc/HOWTO_ADD_NETLINK.md).
- Do not add direct calls to `tprints_field_name()` outside
  `src/print_fields.c` and `src/print_fields.h`, even in decoder-local
  macros. Use a `PRINT_FIELD_*` helper; if none fits, add the helper in
  `print_fields` and call it from the decoder. Existing direct calls
  outside `print_fields` are legacy code, not examples to follow.
- Before decoding a structure, check the sizes and field offsets you
  rely on across personalities. If they differ, read
  [README-mpers.md](doc/README-mpers.md) before choosing a fetch method.
- Before adding an xlat table, read [README-xlat.md](doc/README-xlat.md)
  and check the UAPI values before choosing a lookup mode. For a UAPI
  refresh, follow [the xlat update guide](doc/HOWTO_UPDATE_XLAT_AFTER_UAPI.md).

## Building and Testing

For a fresh Git checkout:

```bash
./bootstrap
./configure
make -j$(nproc)
```

Rebuild normally for edits to existing sources. Rerun `./bootstrap` and
`./configure` when changing inputs that enumerate generated targets,
such as adding an xlat table or changing test registration.

Before choosing a fixture or runner, read [HOWTO_TEST.md](doc/HOWTO_TEST.md).
Follow a comparable test from fixture through runner and registration.
Add tests for new features and bug fixes. After building, run the affected
tests, then the full suite:

```sh
make -C tests check TESTS='openat.gen.test'
make -j$(nproc) check
```

Replace the example with the affected tests. Report skips as skips,
not as verification of the expected output.

## Commit Message Requirements

You MUST read `doc/COMMIT-MESSAGES.md` before writing any commit message.
Strace uses strict ChangeLog-format commit messages for automated ChangeLog
generation.

Include a ChangeLog entry for every changed file. State the purpose
and approach without restating the implementation. Put non-trivial
technical details in comments near the relevant code.

Structure:
```
summary line (imperative mood, <72 chars)

Purpose and approach (omit if already clear from the summary and entries).

* file.c (function_name): Description of change.
(another_function): Another change in same file.
* file2.c: Description.
```

When you create or amend a commit with AI assistance, append this trailer
using your actual agent name and model version:
```
Assisted-by: AGENT_NAME:MODEL_VERSION
```
Keep existing `Assisted-by` trailers and do not add an identical one
twice.

Reference kernel commits when updating for kernel changes.
Update `NEWS` for [noteworthy user-visible changes](doc/COMMIT-MESSAGES.md#what-belongs-in-news).
