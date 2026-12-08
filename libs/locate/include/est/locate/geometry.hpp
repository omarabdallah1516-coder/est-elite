#pragma once

#include <optional>
#include <stdexcept>
#include <vector>

namespace est::locate {

/// A point in target coordinates: millimetres from the target centre,
/// +x to the right and +y up as seen by the shooter.
struct Point2 {
    double x_mm = 0.0;
    double y_mm = 0.0;
};

/// Physical arrangement of the sensors of one target, as calibrated.
struct SensorLayout {
    std::vector<Point2> positions;  ///< one per channel
    /// Fixed extra delay of each channel (front end, comparator, wiring) in µs.
    /// Same size as positions. Only differences between channels matter.
    std::vector<double> channel_delay_us;

    /// Throws std::invalid_argument unless there are >= 3 channels, sizes match
    /// and all values are finite.
    void validate() const;
};

/// Arrival time of the acoustic front at each channel, in µs on the target's own clock.
/// std::nullopt marks a channel that did not trigger; it is never replaced by a guess.
struct ArrivalSet {
    std::vector<std::optional<double>> arrival_us;
};

/// Speed of sound in dry air in mm/µs at the given temperature (°C).
/// c = 331.3 * sqrt(1 + T / 273.15) m/s. Humidity is not modelled (effect < 0.4 %).
[[nodiscard]] double speed_of_sound_mm_per_us(double temperature_c);

}  // namespace est::locate
