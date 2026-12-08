# EST ELITE

Electronic shooting target and competition management system for ISSF 10m Air Pistol and
10m Air Rifle.

> **Status: Phase 2 (project foundation).** The build, core types, database layer and
> automated tests exist. There is no scoring engine, hardware communication or user
> interface yet. Nothing has been validated on real target hardware. EST ELITE is not
> ISSF-approved (ISSF Technical Rules 6.3.2.1) and makes no such claim.

## What exists today

| Area | State | Evidence |
| --- | --- | --- |
| Build system (CMake, presets, vcpkg manifest) | Implemented | Builds with GCC 13 and Clang on Linux with warnings as errors |
| Core types: data-source labels, UTC timestamps | Implemented | Unit tests |
| SQLite database: schema v1, migrations, transactions, verified backups | Implemented | Unit and integration tests |
| Database-enforced integrity (immutable shots, no mixed data sources, append-only audit) | Implemented | Schema tests, plus mutation check that removing a rule fails the tests |
| Windows (MSVC) build | Configured in CI | **Not yet run**: the first CI run happens when the repository is on GitHub |
| Scoring engine, localization, protocol, UI, reports | Not started | Planned, see roadmap |

## Repository layout

```
libs/core        Pure C++ types shared by every module (no I/O, no Qt)
libs/data        SQLite access, migrations, backups
libs/data/migrations   Versioned SQL schema (embedded into the binary at build time)
tests/           GoogleTest suites
tools/analysis   Python research tools (not part of the production path)
docs/            Architecture, decisions, standards, assumptions
```

## Building

### Linux

```bash
sudo apt-get install -y cmake ninja-build g++ libsqlite3-dev libgtest-dev
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
```

### Windows 10/11

Requirements: Visual Studio 2022 (Desktop development with C++), CMake 3.25+, and
[vcpkg](https://github.com/microsoft/vcpkg) with `VCPKG_ROOT` set.

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-debug
ctest --preset windows-debug
```

vcpkg installs SQLite and GoogleTest automatically from `vcpkg.json`.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Roadmap](docs/ROADMAP.md)
- [Coding standards](docs/CODING_STANDARDS.md)
- [Hardware assumptions](docs/HARDWARE_ASSUMPTIONS.md)
- [Rules still to verify](docs/RULES_TO_VERIFY.md)
- [Review of the earlier Surehand / EST Target code](docs/LEGACY_REVIEW.md)
- [Architecture decision records](docs/adr/)
