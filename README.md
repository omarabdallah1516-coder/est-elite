# EST ELITE

Electronic shooting target and competition management system for ISSF 10 m Air Pistol
and 10 m Air Rifle.

> **Status: release 0.1.0, software complete for a first hardware trial.** The desktop
> application, scoring, localization, calibration, competitions with finals, reports,
> validation tools and a Windows installer exist and are covered by automated tests.
> **Everything has been tested with simulated targets only.** No real target has been
> connected, the target firmware is not written yet, and the rule sets are not yet
> verified against the current ISSF edition. EST ELITE is not ISSF-approved (ISSF
> Technical Rules 6.3.2.1) and makes no such claim. See
> [Known limitations](docs/KNOWN_LIMITATIONS.md).

## What exists

| Area | State | Evidence |
| --- | --- | --- |
| Scoring: decimal, integer, inner ten, uncertainty range | Implemented | 2,022-case exact reference dataset, 30,000 randomised property checks |
| Shot localization with 95 % uncertainty | Implemented | Noise-free error < 1e-6 mm; 95 % radius covers the truth in about 95 % of simulated shots |
| Calibration profiles (sensor positions, channel delays) | Implemented | Simulated target with misplaced sensors: worst error > 1 mm before, < 0.3 mm after |
| Target protocol, discovery, store-and-forward, reconnection | Implemented | Tests over real TCP/UDP sockets with the simulated target |
| Database (SQLite): immutable shots and raw data, append-only corrections and audit, migrations, verified backups | Implemented | Schema and migration tests |
| Sessions, athletes, referee decisions | Implemented | Unit and end-to-end tests |
| Competitions: start list, qualification ranking with tie-breaks, finals with eliminations | Implemented, rules **not verified** | Eight simulated targets run a qualification and a final in the tests |
| Desktop app (Qt Quick): several stations, competition, live results | Implemented | UI tests drive the real QML offscreen |
| Arabic interface, right to left | Implemented, translation not yet reviewed by a native-speaking official | Test checks every on-screen text has an Arabic entry; a UI test runs a session in Arabic and switches back |
| Reports: PDF, Excel, CSV | Implemented | Totals checked against independent SQL; files read back independently |
| Validation tools (`est-validate`) and validation report | Implemented | [VALIDATION.md](docs/VALIDATION.md) |
| Windows installer (NSIS) and portable ZIP | Implemented | CI installs silently on Windows Server 2022, starts the app, uninstalls |
| Target firmware (ESP32) | **Not started** | Needs the hardware decisions in Phase 1b |
| Accuracy on real hardware | **Not measured** | Needs a physical target |

## Programs

| Program | Purpose |
| --- | --- |
| `est-desktop` | The range application ([user manual](docs/USER_MANUAL.md)) |
| `est-calibrate` | Calibrates a target from reference shots ([calibration guide](docs/CALIBRATION_GUIDE.md)) |
| `est-validate` | Accuracy studies and comparison with reference measurements ([validation](docs/VALIDATION.md)) |
| `est-simulator` | A simulated target speaking the real protocol (SIMULATION data only) |

## Repository layout

```
apps/            est-desktop (Qt Quick), est-calibrate, est-validate, est-simulator
libs/core        Shared types: data sources, timestamps
libs/data        SQLite access, migrations (libs/data/migrations), backups
libs/scoring     Target geometry, scoring, statistics
libs/rules       Versioned, cited rule-set JSON files and their parser
libs/locate      Time-of-arrival solver and calibration fit
libs/proto       Target protocol codec
libs/sim         Physical model of an acoustic target (SIMULATION only)
libs/pipeline    One transaction per shot: raw data, localization, score
libs/session     Athletes, sessions, corrections, competitions, finals
libs/calibration Calibration profiles from reference sessions
libs/device      Qt networking: target link, discovery, station service, simulated target
libs/validation  Accuracy metrics and studies
libs/reports     PDF, Excel and CSV reports
libs/app         Application logic exposed to QML (tested headless)
tests/           GoogleTest suites, QML UI tests
tools/           Python research tools and the scoring reference generator
docs/            Manuals, architecture, decisions, protocol, validation, limitations
```

## Build

### Linux

```bash
sudo apt-get install -y cmake ninja-build g++ libsqlite3-dev libgtest-dev nlohmann-json3-dev \
  libeigen3-dev qt6-base-dev qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-controls \
  qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtquick-templates \
  qml6-module-qtqml-workerscript
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
```

### Windows 10/11

Requirements: Visual Studio 2022 (Desktop development with C++), CMake 3.25+, Qt 6.8 for
MSVC 2022 64-bit, and [vcpkg](https://github.com/microsoft/vcpkg) with `VCPKG_ROOT` set.

```powershell
cmake --preset windows-msvc -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64
cmake --build --preset windows-debug
ctest --preset windows-debug
```

Installer and ZIP:

```powershell
cmake --build --preset windows-release
cpack --config build/windows-msvc/CPackConfig.cmake -C Release
```

vcpkg installs SQLite, GoogleTest, nlohmann/json and Eigen from `vcpkg.json`.

## Documentation

- [Installation](docs/INSTALL.md)
- [User manual](docs/USER_MANUAL.md)
- [Calibration guide](docs/CALIBRATION_GUIDE.md)
- [Validation report](docs/VALIDATION.md)
- [Known limitations](docs/KNOWN_LIMITATIONS.md)
- [Rules still to verify](docs/RULES_TO_VERIFY.md)
- [Architecture](docs/ARCHITECTURE.md) and [decision records](docs/adr/)
- [Roadmap](docs/ROADMAP.md)
- [Target protocol](docs/PROTOCOL.md)
- [Hardware assumptions](docs/HARDWARE_ASSUMPTIONS.md)
- [Coding standards](docs/CODING_STANDARDS.md)
- [Review of the earlier Surehand / EST Target code](docs/LEGACY_REVIEW.md)
