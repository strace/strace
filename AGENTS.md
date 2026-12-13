# AGENTS.md

This file provides guidance to AI coding agents when working with code in this
repository.

## Project Overview

strace is a diagnostic, debugging and instructional userspace utility for Linux
that monitors and tampers with interactions between processes and the Linux
kernel. It traces system calls, signal deliveries, and process state changes
using the kernel's ptrace facility.

The codebase supports 30+ architectures and maintains backward compatibility
across many Linux kernel versions. Development emphasizes accurate syscall
decoding, comprehensive constant translation (xlat), and strict commit message
formatting for automated ChangeLog generation.

## Build System

### Initial Setup (Git Clone)

```bash
./bootstrap
./configure
make -j$(nproc)
make -j$(nproc) check
```

The `bootstrap` script generates necessary autoconf/automake files.

### Testing

See `doc/HOWTO_TEST.md` for running tests.

## Directory Structure

- **src/** - Main source code (~70K lines)
- **tests/** - Comprehensive test suite with per-syscall tests
- **bundled/** - Bundled Linux UAPI headers for build portability
- **maint/** - Maintenance scripts for xlat generation, ioctl tables, release management
- **doc/** - Developer documentation

See `doc/INTERNALS.md` for key files and `doc/README.md` for the documentation
index.

## Commit Message Requirements

You MUST read `doc/COMMIT-MESSAGES.md` before writing any commit message.
Strace uses strict ChangeLog-format commit messages for automated ChangeLog
generation.

State the purpose and approach directly without restating the implementation.
Document non-trivial technical details in comments near the relevant code.

Structure:
```
summary line (imperative mood, <72 chars)

Purpose and approach (omit if already clear from the summary and entries).

* file.c (function_name): Description of change.
(another_function): Another change in same file.
* file2.c: Description.
```

AI-assisted commits must end with:
```
Assisted-by: AGENT_NAME:MODEL_VERSION
```

Reference kernel commits when updating for kernel changes.
Update `NEWS` for user-visible changes.

## Code Style

Tabs for indentation, `/* */` comments only (no `//`), 80-character line limit.
See `CONTRIBUTING.md` for the full style guide.

## Development Workflow

Follow the relevant guide in `doc/`:

- **New syscall**: `doc/HOWTO_ADD_SYSCALL.md`
- **New ioctl decoder**: `doc/HOWTO_ADD_IOCTL.md`
- **New netlink decoder**: `doc/HOWTO_ADD_NETLINK.md`
- **New xlat tables**: Read [doc/README-xlat.md](doc/README-xlat.md) and check
  the UAPI values before choosing a lookup mode.
- **Xlat updates**: `doc/HOWTO_UPDATE_XLAT_AFTER_UAPI.md`
- **Writing or changing tests**: Read [doc/HOWTO_TEST.md](doc/HOWTO_TEST.md)
  before choosing a test structure.

## Important Files

- **src/defs.h** - Main header with core definitions and function declarations
- **src/sysent.h** - Syscall table entry structures
- **NEWS** - Release notes (update for user-visible changes)

See `doc/INTERNALS.md` for architecture details and the complete file reference.

## Architecture Considerations

CI currently tests x86, x86_64, and aarch64. See `doc/README-mpers.md`
for multi-architecture and multi-personality considerations.

## Resources

- GitHub repository: https://github.com/strace/strace
- Issue tracker: https://github.com/strace/strace/issues
- Contribution guide: `CONTRIBUTING.md`
- Documentation index: `doc/README.md`
