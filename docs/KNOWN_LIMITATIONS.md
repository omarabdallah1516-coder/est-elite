# Known limitations

Kept current with every phase. Nothing below is hidden in the code: each item is either
enforced (the software refuses) or reported (status, flag or log message).

## Summary for release 0.1.0

What stands between this release and official use, most important first:

1. **No real target has been tested.** All accuracy, calibration and device results come
   from the simulator or test fixtures. The target firmware does not exist yet, and the
   hardware's timing accuracy is unknown. ISSF requires 0.40 mm (pistol) and 0.125 mm
   (rifle); simulation shows the hardware needs about 0.6 µs (pistol) and 0.2 µs (rifle)
   timing noise or better per channel (`VALIDATION.md`).
2. **Rule sets are unverified.** Ring sizes, tie-breaks and the final format come from
   the 2023 ISSF rules as read during development and are marked `verified: false` until
   checked against the current edition (`RULES_TO_VERIFY.md`).
3. **Not ISSF-certified**, and no claim is made.
4. **Installer tested only on CI** (Windows Server 2022, silent install, start check,
   uninstall). A clean install on fresh Windows 10 and 11 PCs, Excel opening the exported
   files, and a full day of range use are still to be done by a person.
5. **Range network must be isolated**: the target link has no encryption or
   authentication.
6. Missing features: team events, application accounts and roles, remembered station
   setup, save dialog for reports, cross-session analytics, calibration from inside the
   app, Arabic reports.

## Not yet verified on real hardware

- No real acoustic target has been connected yet. Every localization, calibration and
  device test result so far uses the simulator or test fixtures, and is labelled as such.
- Timing accuracy of the planned Generation A/B hardware is unknown. In simulation,
  1 µs of timing noise per channel gives about 0.6 mm (95 %) of position error, which is
  wider than one pistol decimal step (0.8 mm in radius) and far wider than ISSF's EST
  accuracy requirement (0.40 mm pistol, 0.125 mm rifle). Shots whose uncertainty could
  change the decimal score are stored as `BOUNDARY_UNCERTAIN`, not as clean results.
- The 95 % radius includes a calibration term (`model_sigma_mm`). A real target on the
  nominal (uncalibrated) layout uses 1 mm, so most of its shots are flagged near a line
  until it is calibrated with `est-calibrate` (see `CALIBRATION_GUIDE.md`). A calibrated
  target uses the term measured by the calibration's leave-one-out check.
- Calibration has only been exercised with simulated targets. Its accuracy on a real
  target depends on how well the reference positions are measured; that error is part
  of the leave-one-out figure and cannot be separated from the target's own error.

## Rules

- The rule sets (ISSF 10 m air pistol and air rifle, 2023 edition values) are marked
  `verified: false` until checked against the current ISSF edition; see
  `RULES_TO_VERIFY.md`. This software is not ISSF-certified.

## Device service (Phase 4b)

- Shots that arrive while no session is set are not acknowledged; the target keeps them
  and the desktop asks for them again (ResendUnacked) when a session is set. Shots fired
  while a session is in PREPARATION or PAUSED are stored as INVALID with their position
  and the reason; whether such a shot counts is a referee decision, recorded with a correction (Phase 6a).
- INVALID shots keep their shot number, so a match can show 60 numbers with fewer than
  60 scored shots until the referee resolves them.
- A target whose shot counter restarts produces sequence conflicts that need an operator;
  firmware must persist the counter (see `PROTOCOL.md`).
- Ingest runs on the thread that owns the connection. At the expected rate (one shot
  every few seconds per target) this is fine; it has not been load-tested with many
  targets yet (two simulated targets tested together).
- The link has no authentication or encryption; it is meant for an isolated range
  network. Discovery beacons can be spoofed on that network; they only suggest an
  address and never bypass the Hello and data-source checks.

## Desktop app (Phase 5)

- Stations are added in the window each time the app starts; the number of stations and
  their target addresses are not remembered yet.
- A target can serve one station at a time; a second station that connects to the same
  device id is disconnected with a message.
- A target without a calibration profile uses a nominal 200 mm sensor square; the UI says
  so in a permanent banner. Calibration is fitted with the `est-calibrate` command-line
  tool, not from inside the app; the app picks the newest profile up when a session
  starts and records it with the session.
- The nominal layout is a 4-sensor square. Targets with another sensor count or shape
  need their nominal layout added before they can be calibrated.
- The operator recorded in the audit log is the operating-system user name; there are
  no application accounts or roles yet.

## Interface language (Phase 10a)

- The window is available in English and Arabic (right to left). The Arabic texts were
  written during development and have not yet been reviewed by an Arabic-speaking range
  officer or referee; terms such as relay (الدفعة), firing point (موقع الرماية) and inner
  ten (العشرة الداخلية) should be checked against the terms the national federation uses.
- Messages that come from deeper layers (database, protocol, report writers, the reasons
  stored with a shot) stay in English, also in the Arabic window. Messages from the
  window and its controllers are translated.
- Reports (PDF, Excel, CSV) are in English only.
- Scores and numbers use Western digits in both languages.
- A test fails if any text marked for translation has no Arabic entry, if an entry is no
  longer used, or if its `%1` placeholders differ.

## Localization

- The solver assumes a straight acoustic path and a uniform speed of sound from one
  temperature reading. Humidity is not modelled (< 0.4 % effect on speed).
- Multi-start search covers the sensor frame plus 20 mm; impacts further outside are
  reported as `OUTSIDE_SENSOR_AREA`, never scored.

## Competition (Phase 6a)

- Referee corrections are stored as new rows; the original shot never changes. Rescoring
  uses a position the referee measured (for example with a gauge); the software does not
  check that measurement.
- Qualification ranking uses the tie-break order in the rule-set JSON. That order is not
  yet checked against rule 6.15 of the current ISSF edition. Athletes still level after
  every tie-break share a rank and are flagged `tied` for the jury; there is no automatic
  shoot-off.
- Team events and mixed-team finals are not implemented.
- Finals: the format (rule set version 2023.3) is unverified. Series times are shown but
  not enforced; the software does not issue range commands or time limits. Shots fired
  after an athlete's elimination, or beyond the final's last shot, are shown as not
  counted. Shoot-offs are fired outside the final's sessions and their result is
  recorded by the referee as a decision.
- A final needs exactly the rule set's number of ranked finalists; smaller fields are
  refused rather than run with a guessed format.

## Reports (Phase 7)

- Reports are written to "Documents/EST ELITE Reports" with a UTC time stamp in the file
  name; there is no file-save dialog yet.
- Every report states its data source and whether the rule set is verified; a SIMULATION
  or unverified report carries a coloured banner in the PDF. Reports are not ISSF result
  lists and do not follow an official layout.
- Excel files are written without compression (larger files, same content). They were
  checked with openpyxl and an independent ZIP reader in the tests, not yet opened in
  Microsoft Excel.
- Long names are shortened with "..." in PDF tables; CSV and Excel keep the full text.
- Analytics are per session (average, best/worst, mean point of impact, group size,
  standard deviation). Trends across sessions are not implemented yet.

## Installation and delivery (Phase 9)

- The installer and programs are not code-signed; Windows SmartScreen warns on first
  run. Sign them before giving them to clubs.
- The installer has been run only by CI on Windows Server 2022 (silent install, start
  with `--smoke-test` with nothing but Windows on PATH, uninstall). It has not yet been
  run on a fresh Windows 10 or Windows 11 PC by a person.
- Only 64-bit Windows 10/11 is packaged. Linux builds and installs from source; there is
  no Linux package.
- There is no automatic update. Installing a newer version over an older one keeps the
  data; the database is upgraded with a verified backup first.
- Calibration is done with the `est-calibrate` command-line tool; there is no
  calibration screen in the app yet.
