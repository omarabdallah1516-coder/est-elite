# Roadmap

| Phase | Track | Exit criteria | State |
| --- | --- | --- | --- |
| 1. Analysis | Both | Architecture approved | Done (approved 2026-12-08) |
| 1b. Hardware characterisation | Hardware | Measured timing noise per channel and mm accuracy on 100+ reference shots | Not started; needs hardware details |
| 2. Foundation | Software | CI green on Windows and Linux; migration and backup tests pass | Done: CI green on Linux and Windows (PR #1) |
| 3. Scoring engine | Software | 100% reference dataset pass; property tests; cited rule values | Done (PR #2); values cited but rules not yet confirmed against the current edition |
| 4a. Localization, calibration, protocol codec, simulator model | Software | Solver round trip < 1e-6 mm; uncertainty coverage 93–97%; fault injection | Done in simulation (coverage 94.8 %), PR #3 |
| 4b. Device service and simulator server | Software | Discovery, reconnection, store-and-forward over TCP with the simulator | Done with the simulator (PR #4); no real target tested yet |
| 4b. Generation B hardware | Hardware | Pistol bench target met or real limit documented | — |
| 5. Desktop UI | Software | Every control works with simulator and replay | 5a session model (PR #5) and 5b station app (PR #6) done with the simulator; replay input comes with Phase 7 |
| 6. Competition | Software | Two simulated targets run qualification and final | In progress: 6a corrections, competitions and qualification ranking; 6b several stations in one window, start list, live results and referee dialog (PR #8); 6c finals with eliminations and shoot-off decisions, eight simulated targets tested |
| 7. Analytics and reports | Software | Report numbers match database queries | Done in tests: session statistics, CSV, Excel and PDF for sessions, qualification and final; totals checked against independent SQL |
| 8. Validation | Both | Acceptance thresholds met on hardware or limits documented | Software side done (`VALIDATION.md`, `est-validate`, calibration uncertainty in the solver); hardware validation waits for a real target |
| 9. Delivery | Both | Clean install on fresh Windows 10 and 11 | Software side done: 9a calibration workflow (`est-calibrate`, `CALIBRATION_GUIDE.md`); 9b Windows installer and ZIP (CI installs silently, starts the app, uninstalls), `INSTALL.md`, `USER_MANUAL.md`, final limitations summary. Install on fresh Windows 10/11 PCs by a person still to do |
| 10a. Arabic interface | Software | Every screen text in Arabic, right-to-left layout, switch at run time | Done: Arabic translation file, language switch in the window (remembered), mirrored layout with the target kept unmirrored, translation coverage test, Arabic UI test, Arabic start check in CI. Review of the Arabic terms by an official still to do |

Priority: air pistol first. Air rifle decimal scoring (0.125 mm) is a stretch goal.
