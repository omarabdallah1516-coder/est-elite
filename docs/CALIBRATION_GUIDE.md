# Calibration guide

How to calibrate an EST ELITE acoustic target, check the result and keep it valid.

> **Status.** The calibration software is implemented and tested with simulated targets
> only. No real target has been calibrated yet. The procedure below is what the software
> supports; the numbers you get from real hardware are what decide whether the target is
> good enough, not this guide.

## 1. What calibration does

A target locates a shot from the times its sensors hear the impact. The solver needs to
know where each sensor really is and the fixed delay of each channel (front end,
comparator, wiring). Without a calibration it assumes a perfect 200 mm square with no
delays. Real sensors are never exactly there: 1–2 mm of misplacement gives errors of
more than 1 mm on the target, more than a whole pistol decimal step.

Calibration measures those values from shots whose true position you measured
independently. The result is a **calibration profile**: four sensor positions, four
channel delays, their uncertainties, and an extra position uncertainty that the solver
adds to every shot so that the "near a line" flag stays honest.

While a real target has no profile, the app shows a yellow banner ("Sensor layout not
calibrated") and adds 1 mm of uncertainty to every shot, so most shots near a ring are
flagged `BOUNDARY_UNCERTAIN`. That is deliberate: an uncalibrated target must not produce
clean-looking decimal scores.

## 2. When to calibrate

- A new target, before its first real session.
- After a sensor, the sensor frame, the front-end board or the card holder was moved,
  replaced or repaired.
- After a firmware change that touches signal capture or timing.
- When a check (section 7) shows errors above the requirement.
- Periodically: at least before each competition. How often a target drifts is not yet
  known; measure it during the hardware trials and update this guide.

## 3. What you need

- The target mounted in its final position, powered for at least 15 minutes so its
  electronics and the air around it have reached a steady temperature. The target must
  report a temperature: shots without a valid temperature reading are not used.
- Paper target cards in the card holder, exactly as in competition. The card position
  defines the coordinate frame: calibration aligns the scoring to the card's centre, so
  the card holder must hold every card in the same place.
- A way to measure each hole's centre in millimetres from the card centre to a small
  fraction of the requirement. ISSF requires 0.40 mm (pistol) and 0.125 mm (rifle) accuracy
  (ISSF Technical Rules 2023, 6.3.2.2). Aim for a reference measurement at least three
  times better: about 0.13 mm for pistol and 0.04 mm for rifle. A flatbed scan at 1200 dpi
  (0.021 mm per pixel) with careful centre fitting, or a measuring microscope, can reach
  this; a ruler cannot.
- The desktop app installed on the range PC, and the `est-calibrate` tool (installed in
  the same `bin` folder).

## 4. Record the reference session

1. Start EST ELITE, add a station and connect to the target. Check the station shows the
   target's own name, not `SIM-…`, and that there is **no** orange SIMULATION banner.
2. Create an athlete called "Calibration" (or use the operator's name).
3. Start a **TRAINING** session with the rule set of the discipline the target is used
   for, and switch **Sighters off**: reference shots must be match shots, numbered 1, 2,
   3, …
4. Note the session number shown at the top of the session box ("Session 12 · …").
5. Fire at least **20 shots, better 30–40**, spread over the whole scoring area and a
   little beyond, not only the centre: for example a 5 × 5 grid from −60 mm to +60 mm in
   both directions. Shots only near the centre cannot tell sensor positions from channel
   delays, and the fit will say so.
6. Make every hole identifiable by its shot number: change the card after every shot, or
   shoot each grid point on a fresh area and write the shot number next to the hole
   immediately. One wrong number spoils the fit (the tool detects this, see section 6).
7. Complete the session.

## 5. Measure the holes

For each shot, measure the centre of the hole relative to the centre of the card:

- `x_mm`: millimetres to the **right** of the centre, as seen by the shooter;
- `y_mm`: millimetres **above** the centre.

Write a CSV file (UTF-8, `.` as the decimal mark, header line exactly as shown):

```
shot,x_mm,y_mm
1,-60.02,-59.97
2,-59.95,-30.04
3,-60.10,0.03
```

Each shot number at most once. Shots you could not measure are simply left out; shots in
the file that the target did not record are listed by the tool and ignored.

## 6. Fit and store the profile

Open a Command Prompt in the `bin` folder of the installation (by default
`C:\Program Files\EST ELITE\bin`) and run, with your session number and file:

```
est-calibrate fit --session 12 --reference C:\cal\target3-2026-12-10.csv
```

Without `--database` the tool uses the app's own database
(`%APPDATA%\EST ELITE\EST ELITE\est-elite.db`). Close nothing: the tool can run while the
app is open.

Options:

| Option | Meaning |
| --- | --- |
| `--timing-sigma US` | Expected timing noise of one channel in µs (default 0.5). Use the value measured during the hardware characterisation. The fit's residual is compared with it. |
| `--half-side MM` | Half the side of the nominal sensor square (default 100). |
| `--notes TEXT` | Stored with the profile, e.g. "after replacing sensor 2". |
| `--store --actor NAME` | Store the profile (recorded in the audit log under NAME). |

The tool prints a report:

- **Sensor table**: nominal and fitted position, shift, uncertainty and channel delay of
  each sensor. Shifts of 1–3 mm are normal; more than 20 mm means the wrong sensor
  layout or swapped channels, and the profile is refused.
- **Fit residual**: how well the arrival times agree with the reference positions. It
  should be close to the timing noise. Much larger (over three times) means wrong shot
  numbers, a poorly measured reference, echoes, or a faulty channel; the profile is
  refused.
- **Leave-one-out check**: every reference shot is located again with a profile fitted
  **without** that shot, and compared with its measured position. RMS, 95th percentile
  (p95) and maximum error are printed, with the ISSF requirement for pistol and rifle.
  This is the best estimate of the target's accuracy that the calibration itself can
  give. It includes the error of your reference measurement.
- **Uncertainty added to every shot**: from the 95 % upper bound of the leave-one-out
  errors, minus what timing noise already explains.
- **Problems**: any reason the profile must not be used. When there is one, the tool
  exits with code 3 and stores nothing, even with `--store`.

If the report has no problems and the p95 is within the requirement of the discipline,
store it:

```
est-calibrate fit --session 12 --reference C:\cal\target3-2026-12-10.csv --store --actor "Omar"
```

`est-calibrate list` shows every stored profile, newest first.

Profiles are never changed or deleted. A newer profile for the same target replaces the
older one for **new** sessions only.

## 7. Use and check

- Sessions **started** after the profile was stored use it. The station shows
  "Calibration profile N (date), ±x mm added" in green instead of the yellow banner, and
  the session report (PDF, Excel, CSV) names the profile in its "Calibration" line.
- A session keeps the profile it started with, even if a newer one is stored later, so
  its results can always be reproduced.
- **Check with fresh shots.** The leave-one-out figure comes from the same shots that
  made the fit. Before trusting the target, shoot a separate session of at least 20 shots,
  measure them the same way, and compare with:

  ```
  est-validate reference --database "%APPDATA%\EST ELITE\EST ELITE\est-elite.db" --session 13 --reference C:\cal\check.csv
  ```

  The report gives the error percentiles, how often the reported 95 % radius covered the
  measured position, and how many decimal scores differ. See `VALIDATION.md` for the
  acceptance criteria.

## 8. Troubleshooting

| Message | Likely cause | What to do |
| --- | --- | --- |
| "arrival times disagree with the reference positions" | Wrong shot number in the CSV, swapped x/y or sign, a badly measured hole, an echo | Check numbering and axis directions; remeasure; fire again |
| "sensor N fitted … mm from its nominal place" | Channels wired in another order than the layout, or another sensor geometry | Check wiring against the layout (sensor 1 top left, 2 top right, 3 bottom right, 4 bottom left, as seen by the shooter) |
| "carries no valid temperature" | The target's temperature sensor is missing or faulty | Repair it; the speed of sound must not be guessed |
| "only N usable reference shots" | Too few shots, or many unusable | Fire more (at least 8; 30–40 recommended) |
| "the fit did not converge or the reference shots do not determine every sensor" | Shots all close together or on one line | Spread the shots over the whole area |
| "shot N could not be checked" | Fewer than three channels triggered for that shot, or it cannot be located without its own data | Check the sensors; fire more shots |
| "the session's shots come from N different targets" | More than one target recorded into the session | Calibrate one target per session |
| "This session is SIMULATION data" | The session came from the simulator | Simulator profiles describe no real target; use them only for training |

## 9. Limits

- Calibration cannot be better than the reference measurement, and its error is inside
  the leave-one-out figure: a poor reference makes a good target look worse, never
  better.
- The model assumes straight sound paths at one speed per shot (from the target's
  temperature reading). Draughts, temperature gradients and echoes are not modelled.
- How long a calibration stays valid on real hardware is unknown until it is measured.
