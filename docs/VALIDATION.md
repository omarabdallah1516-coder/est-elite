# Validation report

Status on 2026-12-09. Phase 8 of the roadmap. Nothing here was measured on a real target:
no hardware has been connected yet. This report says what is verified, how, and what the
hardware must achieve before EST ELITE can be trusted for scoring.

## 1. What is verified, and how

| Area | Evidence | Kind |
| --- | --- | --- |
| Scoring geometry (rings, decimals, inner ten) | Reference dataset and property tests (Phase 3) | Automated tests |
| Localization solver | Noise-free round trip < 1e-6 mm over the target; 95 % radius covers the truth in 95.2 % of simulated shots (pure timing noise) | Simulation |
| Protocol, store-and-forward, duplicates, reconnection | Tests over real TCP sockets with the simulated target | Simulation |
| Database integrity (immutability, append-only corrections, migrations, backups) | Automated tests, SQLite triggers | Automated tests |
| Sessions, qualification ranking, finals, referee corrections | Automated tests; eight simulated targets running a qualification and a final | Simulation |
| Desktop UI | QML tests that drive the real UI offscreen; screenshots reviewed | Simulation |
| Reports | Totals checked against independent SQL; Excel read back by an independent ZIP reader and openpyxl | Automated tests |
| Builds | CI on Linux (GCC, Clang, ASan/UBSan) and Windows (MSVC) | CI |

Not verified: any real target, the Generation A/B hardware, timing accuracy of real
sensors, the rule-set values against the current ISSF edition (see `RULES_TO_VERIFY.md`),
and Microsoft Excel opening the exported files.

## 2. Acceptance thresholds

ISSF Technical Rules 2023, rule 6.3.2.2: an EST must be accurate to half a decimal ring:
**0.40 mm for air pistol, 0.125 mm for air rifle**. Whether this is a maximum or a
statistical bound is still to be checked; this report shows the 95th percentile and the
maximum. EST ELITE additionally requires:

- 95 % radius coverage between 93 % and 97 % (the uncertainty must be honest), and
- **no wrong decimal score without a near-line flag** ("wrong and not flagged" = 0.0 %).

## 3. Simulation study

Accuracy through the physical model and the production solver for the planned layout.
Read it as "what the software can deliver if the hardware has these errors".

### Output of `est-validate study --shots 5000` (SIMULATION)

Physical model and production solver; 4 sensors on a 200 mm square; impacts uniform within 30 mm of the centre; 5000 shots per scenario; seed 1. Errors in mm. This is not a measurement of any real target.

#### ISSF_10M_AIR_PISTOL (ISSF requirement 0.400 mm)

| Scenario | Located | p50 error | p95 error | max error | 95 % radius covers truth | Decimal agrees | Integer agrees | Flagged near a line | Wrong and not flagged | p95 within ISSF |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| timing 0.05 µs | 5000 / 5000 | 0.014 | 0.030 | 0.057 | 95.2 % | 98.8 % | 99.9 % | 6.7 % | 0.0 % | yes |
| timing 0.1 µs | 5000 / 5000 | 0.029 | 0.060 | 0.114 | 95.2 % | 97.8 % | 99.8 % | 13.8 % | 0.0 % | yes |
| timing 0.25 µs | 5000 / 5000 | 0.071 | 0.150 | 0.284 | 95.2 % | 94.6 % | 99.6 % | 37.3 % | 0.0 % | yes |
| timing 0.5 µs | 5000 / 5000 | 0.143 | 0.300 | 0.568 | 95.2 % | 88.4 % | 99.2 % | 75.3 % | 0.0 % | yes |
| timing 1 µs | 5000 / 5000 | 0.286 | 0.600 | 1.137 | 95.2 % | 75.9 % | 98.3 % | 100.0 % | 0.0 % | no |
| timing 0.1 µs + sensors ±0.2 mm | 5000 / 5000 | 0.142 | 0.186 | 0.243 | 0.1 % | 89.2 % | 99.2 % | 15.8 % | 4.4 % | yes |
| timing 0.1 µs + sensors ±0.5 mm | 5000 / 5000 | 0.352 | 0.411 | 0.469 | 0.0 % | 71.3 % | 97.6 % | 15.5 % | 21.4 % | no |
| timing 0.1 µs + temperature off by 1 °C | 5000 / 5000 | 0.043 | 0.084 | 0.134 | 77.0 % | 96.1 % | 99.8 % | 14.2 % | 0.2 % | yes |
| timing 0.1 µs + sensors ±0.2 mm, solver told 0.15 mm | 5000 / 5000 | 0.142 | 0.186 | 0.243 | 100.0 % | 89.2 % | 99.2 % | 93.3 % | 0.0 % | yes |
| timing 0.1 µs + sensors ±0.5 mm, solver told 0.4 mm | 5000 / 5000 | 0.352 | 0.411 | 0.469 | 100.0 % | 71.3 % | 97.6 % | 100.0 % | 0.0 % | no |
| timing 0.1 µs + temperature off by 1 °C, solver told 0.05 mm | 5000 / 5000 | 0.043 | 0.084 | 0.134 | 100.0 % | 96.1 % | 99.8 % | 34.2 % | 0.0 % | yes |

#### ISSF_10M_AIR_RIFLE (ISSF requirement 0.125 mm)

| Scenario | Located | p50 error | p95 error | max error | 95 % radius covers truth | Decimal agrees | Integer agrees | Flagged near a line | Wrong and not flagged | p95 within ISSF |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| timing 0.05 µs | 5000 / 5000 | 0.014 | 0.030 | 0.057 | 95.2 % | 97.6 % | 99.7 % | 16.8 % | 0.0 % | yes |
| timing 0.1 µs | 5000 / 5000 | 0.029 | 0.060 | 0.114 | 95.2 % | 94.9 % | 99.4 % | 33.0 % | 0.0 % | yes |
| timing 0.25 µs | 5000 / 5000 | 0.071 | 0.150 | 0.284 | 95.2 % | 86.5 % | 98.2 % | 70.2 % | 0.0 % | no |
| timing 0.5 µs | 5000 / 5000 | 0.143 | 0.300 | 0.568 | 95.2 % | 74.1 % | 96.7 % | 71.0 % | 0.0 % | no |
| timing 1 µs | 5000 / 5000 | 0.286 | 0.600 | 1.137 | 95.2 % | 56.2 % | 93.5 % | 72.8 % | 0.0 % | no |
| timing 0.1 µs + sensors ±0.2 mm | 5000 / 5000 | 0.142 | 0.186 | 0.243 | 0.1 % | 74.2 % | 97.0 % | 33.8 % | 11.4 % | no |
| timing 0.1 µs + sensors ±0.5 mm | 5000 / 5000 | 0.352 | 0.411 | 0.469 | 0.0 % | 46.5 % | 92.6 % | 34.6 % | 27.6 % | no |
| timing 0.1 µs + temperature off by 1 °C | 5000 / 5000 | 0.043 | 0.084 | 0.134 | 77.0 % | 91.2 % | 98.9 % | 33.8 % | 0.1 % | yes |
| timing 0.1 µs + sensors ±0.2 mm, solver told 0.15 mm | 5000 / 5000 | 0.142 | 0.186 | 0.243 | 100.0 % | 74.2 % | 97.0 % | 71.4 % | 0.0 % | no |
| timing 0.1 µs + sensors ±0.5 mm, solver told 0.4 mm | 5000 / 5000 | 0.352 | 0.411 | 0.469 | 100.0 % | 46.5 % | 92.6 % | 75.0 % | 0.0 % | no |
| timing 0.1 µs + temperature off by 1 °C, solver told 0.05 mm | 5000 / 5000 | 0.043 | 0.084 | 0.134 | 100.0 % | 91.2 % | 98.9 % | 69.9 % | 0.0 % | yes |


### Findings

1. **Timing.** Position error grows linearly with timing noise (about 0.6 mm at the 95th
   percentile per 1 µs). Air pistol needs at most about 0.6 µs per channel; air rifle needs
   at most about 0.2 µs. These are the targets for Generation A/B hardware.
2. **Calibration matters as much as timing.** Sensor positions wrong by ±0.2 mm already
   cost 11 % of decimal scores; ±0.5 mm breaks the pistol requirement.
3. **Safety fix made in this phase.** Before this phase the reported uncertainty only
   covered timing noise. With calibration errors it covered the truth in 0 to 77 % of
   shots, and up to 28 % of shots had a wrong decimal score with no near-line flag. The
   solver now takes a `model_sigma_mm` for calibration and temperature uncertainty. With a
   realistic value, coverage is 100 % and no wrong score goes unflagged in any scenario
   above. The flags are the price: more shots are marked near a line.
4. Until a target is calibrated, the app uses 1 mm for real hardware. Most shots will be
   flagged near a line. That is intended: an uncalibrated target is not fit for scoring.

## 4. Hardware validation procedure (for the first real target)

1. Calibrate the target (Phase 4a calibration from shots at known positions) and record
   the calibration residual; set `model_sigma_mm` from it.
2. Shoot at least 100 shots on a fresh paper card in front of the sensors, spread over the
   scoring area, in one REAL_HARDWARE training session.
3. Measure every hole independently (scanner or measuring microscope; gauge for the
   doubtful ones) into `shot,x_mm,y_mm` CSV with the same shot numbers.
4. Run `est-validate reference --database <est-elite.db> --session <id> --reference
   <file.csv>`. Only a REAL_HARDWARE session counts; the tool says so otherwise.
5. Accept for air pistol when the p95 error is at most 0.40 mm, coverage is 93 to 97 %,
   and "wrong and not flagged" is 0.0 %. Otherwise record the measured limits in
   `KNOWN_LIMITATIONS.md` and do not use the target for official scoring.
6. Repeat at two temperatures (for example 18 and 26 °C) and after a power cycle.

## 5. Verdict

The software is ready for a hardware trial. **EST ELITE is not validated for scoring**:
the hardware, its timing accuracy and its calibration are unmeasured, and the rule sets
are unverified. It is not ISSF-certified.
