# Hardware assumptions

These are working assumptions, not verified facts. Each one is replaced by a measurement
as soon as the hardware is available.

| # | Assumption | Why it matters | How it will be verified |
| --- | --- | --- | --- |
| H1 | First target discipline is 10m Air Pistol | Sets the accuracy target to 0.40 mm (half a decimal ring, ISSF rule 6.3.2.2) | Confirmed by the project owner |
| H2 | Sensing principle is acoustic time of arrival with 4 sensors at the corners | Drives the solver and calibration design | Generation A bench |
| H3 | Existing parts: ESP32, 4 MAX4466 microphone boards, ADS1115 | ADS1115 (860 samples/s) cannot time arrivals; it is excluded from timing | Owner to confirm parts list |
| H4 | Comparators (LM393/LM339) are available or obtainable | Needed for the Generation A bench (sketch `surehand_esp32_1`) | Owner to confirm |
| H5 | Sensor spacing about 160–230 mm | Simulation used a 200 mm square; real spacing must be measured | Measure and then calibrate |
| H6 | Pellet speed about 150–175 m/s | Timing of muzzle blast vs impact (~29 ms vs ~60 ms at 10 m) | Chronograph or acoustic measurement |
| H7 | Chamber temperature is measured inside the target | 1 °C error moves a shot 50 mm off centre by about 0.1 mm | Add sensor in Generation A |
| H8 | All timing on one clock on the target board; Wi-Fi only carries data | No device-to-device clock synchronisation needed | Design rule |

## Known limits of the existing hardware

- ADS1115: one multiplexed converter, 860 samples/s maximum, about 1,160 µs between
  samples. Sound crosses the target in under 1 ms. Unsuitable for TDOA.
- MAX4466 + electret capsule: audio bandwidth, rise times of tens of µs, so a fixed
  comparator threshold can shift timing by microseconds (millimetres of position error).
- Open-frame microphones hear the muzzle blast before the pellet arrives. A sealed
  chamber and event gating are required.
