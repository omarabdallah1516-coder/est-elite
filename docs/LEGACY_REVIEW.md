# Review of the earlier Surehand / EST Target code

Files reviewed (on the owner's computer, not copied into this repository):
`surehand_shooting_pro_31.py` (PyQt5 app), ESP32 sketches `SurehandESP32*`,
`surehand_esp32_1`, `est_target_2.html`, `est_target_desktop.py`.

## Defects confirmed by running the code

1. `score_decimal` subtracts the pellet radius before mapping, so every air rifle shot
   within 2.25 mm of centre scores 10.9 (correct per rule 6.3.3.1: 10.2 at 2.0 mm,
   10.6 at 1.0 mm). Air pistol is also affected near the centre.
2. Scores are rounded instead of truncated to the decimal ring (pistol 20 mm: 8.4 vs 8.5).
3. `Localizer.amps_to_xy` estimates position from loudness, which cannot give millimetre
   accuracy, and clips results to the frame, hiding errors.
4. A demo button inserts random shots through the normal shot path with no label.
5. Microphone geometry differs between versions (350x300, 160x160, ~210 mm).

## Kept as reference

- Ring tables (they match ISSF 2023 values).
- The comparator + GPIO-interrupt TDOA principle in `surehand_esp32_1` (basis for the
  Generation A bench, with hardware capture instead of software interrupts).
- Training/match workflow ideas and the Arabic/English UI text.

No code is copied. EST ELITE reimplements scoring and localization with tests.
