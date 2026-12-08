#include "est/scoring/statistics.hpp"

#include <algorithm>
#include <cmath>

namespace est::scoring {

std::optional<ShotStatistics> compute_statistics(std::span<const ScoredShot> shots) {
    if (shots.empty()) {
        return std::nullopt;
    }
    ShotStatistics s;
    s.count = static_cast<int>(shots.size());
    s.best_decimal_tenths = shots.front().decimal_tenths;
    s.worst_decimal_tenths = shots.front().decimal_tenths;

    // Two-pass mean then deviations: numerically stable for the sizes we handle.
    double sum_x = 0.0;
    double sum_y = 0.0;
    for (const ScoredShot& shot : shots) {
        s.total_decimal_tenths += shot.decimal_tenths;
        s.total_integer += shot.integer_score;
        s.inner_tens += shot.inner_ten ? 1 : 0;
        s.best_decimal_tenths = std::max(s.best_decimal_tenths, shot.decimal_tenths);
        s.worst_decimal_tenths = std::min(s.worst_decimal_tenths, shot.decimal_tenths);
        sum_x += shot.x_mm;
        sum_y += shot.y_mm;
    }
    const auto n = static_cast<double>(s.count);
    s.average_decimal = static_cast<double>(s.total_decimal_tenths) / 10.0 / n;
    s.mpi_x_mm = sum_x / n;
    s.mpi_y_mm = sum_y / n;

    double ss_x = 0.0;
    double ss_y = 0.0;
    double sum_radius = 0.0;
    for (const ScoredShot& shot : shots) {
        const double dx = shot.x_mm - s.mpi_x_mm;
        const double dy = shot.y_mm - s.mpi_y_mm;
        ss_x += dx * dx;
        ss_y += dy * dy;
        sum_radius += std::hypot(dx, dy);
    }
    s.mean_radius_mm = sum_radius / n;
    if (s.count >= 2) {
        s.std_dev_x_mm = std::sqrt(ss_x / (n - 1.0));
        s.std_dev_y_mm = std::sqrt(ss_y / (n - 1.0));
    }

    for (std::size_t i = 0; i < shots.size(); ++i) {
        for (std::size_t j = i + 1; j < shots.size(); ++j) {
            s.extreme_spread_mm =
                std::max(s.extreme_spread_mm,
                         std::hypot(shots[i].x_mm - shots[j].x_mm, shots[i].y_mm - shots[j].y_mm));
        }
    }
    return s;
}

}  // namespace est::scoring
