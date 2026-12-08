#include <cmath>
#include <stdexcept>
#include <string>

#include "est/locate/geometry.hpp"

namespace est::locate {

void SensorLayout::validate() const {
    if (positions.size() < 3) {
        throw std::invalid_argument("a sensor layout needs at least 3 channels");
    }
    if (channel_delay_us.size() != positions.size()) {
        throw std::invalid_argument("channel_delay_us must have one entry per sensor");
    }
    for (std::size_t i = 0; i < positions.size(); ++i) {
        if (!std::isfinite(positions[i].x_mm) || !std::isfinite(positions[i].y_mm) ||
            !std::isfinite(channel_delay_us[i])) {
            throw std::invalid_argument("sensor " + std::to_string(i) + " has a non-finite value");
        }
    }
}

double speed_of_sound_mm_per_us(double temperature_c) {
    if (!std::isfinite(temperature_c) || temperature_c < -50.0 || temperature_c > 70.0) {
        throw std::invalid_argument("temperature outside the supported range (-50..70 °C)");
    }
    return 331.3 * std::sqrt(1.0 + temperature_c / 273.15) / 1000.0;
}

}  // namespace est::locate
