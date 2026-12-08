# EST ELITE

Electronic shooting target and competition management system for ISSF 10m Air Pistol and
10m Air Rifle.

> **Status: Phase 4a.** Build, database, rule sets, scoring engine, shot localization,
> calibration, protocol codec and a simulator model exist with automated tests. There is
> no network service, firmware or user interface yet. Nothing has been validated on real target hardware. EST ELITE is not
> ISSF-approved (ISSF Technical Rules 6.3.2.1) and makes no such claim.

## What exists today

| Area | State | Evidence |
| --- | --- | --- |
| Build system (CMake, presets, vcpkg manifest) | Implemented | Builds with GCC 13 and Clang on Linux with warnings as errors |
| Core types: data-source labels, UTC timestamps | Implemented | Unit tests |
| SQLite database: schema v1, migrations, transactions, verified backups | Implemented | Unit and integration tests |
| Database-enforced integrity (immutable shots, no mixed data sources, append-only audit) | Implemented | Schema tests, plus mutation check that removing a rule fails the tests |
| Windows (MSVC) build | Implemented | CI on Windows Server 2022 |
| Rule sets (ISSF 10m pistol and rifle, 2023 values) | Implemented, **not verified** against the current rule edition | Parser tests; open questions listed in each file |
| Scoring: decimal, integer, inner ten, uncertainty range | Implemented | 2,022-case exact reference dataset, 30,000 randomised property checks, unit tests |
| Shot statistics (average, MPI, std dev, group size, mean radius) | Implemented | Hand-computed test cases |
| Shot localization with uncertainty | Implemented | Noise-free error < 1e-6 mm; 95 % coverage 94.8 % in 4,000 simulated shots |
| Calibration (sensor positions, channel delays) | Implemented | Simulated: worst error 1.42 mm → 0.033 mm |
| Protocol codec (frames, CRC-32, messages, duplicates) | Implemented | Every single-bit error rejected; random-noise and resync tests |
| Network service, firmware, UI, reports | Not started | Planned, see roadmap |
| Accuracy on real hardware | **Not measured** | Needs the physical target (Phase 1b) |

## Repository layout

```
libs/core        Pure C++ types shared by every module (no I/O, no Qt)
libs/data        SQLite access, migrations, backups
libs/data/migrations   Versioned SQL schema (embedded into the binary at build time)
libs/scoring     Target geometry, scoring, statistics (pure functions)
libs/rules       Versioned rule-set JSON files and their parser
tools/reference  Independent generator for the scoring reference dataset
tests/           GoogleTest suites
tools/analysis   Python research tools (not part of the production path)
docs/            Architecture, decisions, standards, assumptions
```

## Building

### Linux

```bash
sudo apt-get install -y cmake ninja-build g++ libsqlite3-dev libgtest-dev nlohmann-json3-dev libeigen3-dev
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

vcpkg installs SQLite, GoogleTest, nlohmann/json and Eigen automatically from `vcpkg.json`.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Roadmap](docs/ROADMAP.md)
- [Coding standards](docs/CODING_STANDARDS.md)
- [Hardware assumptions](docs/HARDWARE_ASSUMPTIONS.md)
- [Rules still to verify](docs/RULES_TO_VERIFY.md)
- [Target protocol](docs/PROTOCOL.md)
- [Review of the earlier Surehand / EST Target code](docs/LEGACY_REVIEW.md)
- [Architecture decision records](docs/adr/)
