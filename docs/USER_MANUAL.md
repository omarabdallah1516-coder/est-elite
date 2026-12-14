# EST ELITE user manual

Version 0.1.0. For range officers, referees and competition organisers.

> **Before you start.** EST ELITE has been tested with simulated targets only. Its rule
> sets are not yet verified against the current ISSF edition and it is not ISSF-certified.
> Do not use its results for official competitions until the checks in
> `VALIDATION.md` and `RULES_TO_VERIFY.md` are done. The app says so on screen with
> permanent banners; they are not meant to be hidden.

Installation: see `INSTALL.md`. Calibration: see `CALIBRATION_GUIDE.md`.

## 1. The window

Three tabs at the top:

- **Stations**: one tab per firing point / target. Each station connects to one target,
  runs sessions and shows the shots.
- **Competition**: competitions, start lists and finals.
- **Results**: live qualification ranking and final standings, and their exports.

**Add station** and **Remove station** (next to the station tabs) change the number of stations. A
station with a session in progress cannot be removed. Stations are not remembered yet:
add them again after restarting the app.

### Language

**Language** (top right in English, top left in Arabic) switches the window between
English and Arabic (العربية) at once, even during a session. In Arabic the window reads
right to left; the target drawing is never mirrored, because left and right on the
target are real directions. The choice is remembered for the next start. To start in a
given language once, run `est-desktop --language ar` (or `en`).

Only the screen changes. Stored data stays the same in both languages: session states,
shot statuses and the reasons stored with a shot (for example "95% uncertainty ... mm")
are kept in English in the database and in reports, and appear in English in the shot
list. Reports (PDF, Excel, CSV) are in English. Scores use Western digits (0-9) in both
languages.

## 2. Connecting a target

1. Power the target on the range network. Within a few seconds it appears in the
   station's **Target** list ("No targets found" until then). Pick it: the address and
   port are filled in.
   Without discovery, type the target's address and port (default 5555).
2. Click **Connect**. The status turns green ("Online · *target name*").
3. One target serves one station. Connecting a second station to the same target is
   refused with a message.

The link reconnects by itself after a dropout. Shots fired while the link is down are
kept on the target and delivered when it is back; none is scored twice.

### Banners

| Banner | Meaning |
| --- | --- |
| Orange **SIMULATION** | The target is the simulator. Its shots are stored as SIMULATION data and can never enter a real-hardware session or competition. |
| Yellow **Rule set not yet verified** | The rule values have not been checked against the current ISSF edition. |
| Yellow **Sensor layout not calibrated** | The target has no calibration profile. Positions are approximate and most shots near a ring are flagged. Calibrate it (`CALIBRATION_GUIDE.md`). |
| Green **Calibration profile N** | The session uses that profile; the extra uncertainty it adds is shown. |
| Red | The last action failed; the message says why. |

## 3. A training session

1. Under **New session**, choose the athlete or type first name, last name (and an
   optional code) and click **Add**.
2. Choose **Type** (TRAINING or CUSTOM for practice), **Rules** (air pistol or air rifle
   rule set) and **Planned match shots** (0 = open-ended).
3. Click **Start session**. The box shows "Session *N* · TRAINING · RUNNING · *athlete*".
4. Sessions start with **Sighting shots**. Switch to **Match shots** when the athlete is
   ready. In qualification and final sessions sighters are no longer allowed after the
   first match shot.
5. Shots appear on the target picture and in the list: number (S for sighters), decimal
   score, `*` for an inner ten, and a status in brackets when the shot is not a clean
   result.
6. **Pause** / **Resume**, **Complete** when finished, or **Abort** with a reason.

### Shot status

| Status | Meaning |
| --- | --- |
| *(none)* | VALID: located with an uncertainty that cannot change the decimal score. |
| `BOUNDARY_UNCERTAIN` | Near a line: the true position could be on either side of a decimal or ring boundary. The score shown is the most likely; a referee should check the card. |
| `INVALID: reason` | Not scored: e.g. fewer than three sensors heard it, the sensors disagree (echo, noise), it is outside the sensor area, or it was fired while the session was paused. The position is kept when there is one. |

## 4. Referee decisions

Click a shot in the list to open **Referee decision**:

- **Accept at the measured position**: the shot counts as measured (e.g. a near-line
  shot confirmed on the card).
- **Rescore at a position measured by the referee**: enter x and y in mm from the centre
  (+x right, +y up, as seen by the shooter); the score is recomputed from that position.
- **Shot does not count**.

Referee name and reason are required. The original shot is never changed: every decision
is stored next to it with time and referee, the latest decision applies, and the
**History** shows all of them. Shots with a decision are marked "(referee)".

## 5. Competitions

On the **Competition** tab:

1. **New competition**: name, venue, rule set and data source. REAL_HARDWARE
   competitions accept only real targets; SIMULATION competitions only the simulator.
2. **Start list**: add athletes (**New athlete**), then **Enter** each one with relay,
   firing point and optional bib.
3. On each station, the **Qualification** row lists entries still waiting. Pick the
   athlete on that firing point and click **Start**: the session takes the competition's
   rule set, shot count and data source.
4. The **Results** tab ranks the qualification live: series totals, inner tens, total,
   and state. Ties are broken by the rule set's tie-break steps; athletes still tied after
   every step are marked "=" and the jury decides.

### Final

1. When every qualification is completed, click **Create final from the qualification**
   on the Competition tab. It takes the top finalists (8 in the current rule sets) and
   refuses when a qualification is unfinished or a tie crosses the cut.
2. On each station, the **Final** row lists finalists waiting; pick one and **Start**.
3. The **Results → Final** tab shows the standings. Eliminations follow the rule set's
   format. When athletes are tied at an elimination, the app waits: after the shoot-off,
   choose the eliminated athlete, enter referee and shoot-off result, and click
   **Record**. Shots beyond an athlete's last counting shot are shown but not counted.

The final format in the rule sets is not yet verified against the current ISSF edition;
the app says so next to the format.

## 6. Reports

- **Session report**: on the station, **Report → PDF / Excel / CSV**.
- **Qualification or final results**: on the Results tab, **Export → PDF / Excel / CSV**.

Files are saved in `Documents\EST ELITE Reports`; **Open folder** opens it. Every report
states the data source, the rule set and whether it is verified, the calibration used
(session reports), the time it was generated, and that EST ELITE is not ISSF-certified.
The same numbers appear in all three formats.

## 7. Tools for officials and technicians

All in the `bin` folder of the installation; run them from a Command Prompt.

| Tool | Use |
| --- | --- |
| `est-calibrate` | Calibrate a target from reference shots; list profiles. See `CALIBRATION_GUIDE.md`. |
| `est-validate reference` | Compare a recorded session with independently measured positions: error percentiles, uncertainty coverage, score agreement. See `VALIDATION.md`. |
| `est-validate study` | Simulation study of accuracy for given hardware errors (SIMULATION only). |
| `est-simulator` | A simulated target for training and demonstrations, e.g. `est-simulator --shots 60 --interval-ms 3000`. Connect a station to `127.0.0.1:5555`. Its shots are always SIMULATION data. |
| `est-desktop --smoke-test` | Checks that an installation is complete. |

## 8. Data and safety

- Every shot is stored with its raw sensor data in one database transaction before the
  target is told it arrived. Shots, raw data, referee decisions, calibration profiles and
  the audit log can never be edited or deleted, by design.
- Simulated and real data can never be mixed in one session or competition.
- The database is upgraded automatically by newer versions, after a verified backup.
- Back up the database regularly (`INSTALL.md`).
- The range network must be isolated: the target link has no encryption or
  authentication.

## 9. Getting help

`KNOWN_LIMITATIONS.md` lists everything the software does not do yet or has not been
verified on. Report problems with the exact message shown, the time, and the session
number.
